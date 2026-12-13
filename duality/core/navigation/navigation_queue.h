// NavigationQueue<Graph>: path requests served in order, with a budget of work per frame.
// When ten enemies react at once, their searches spread over several frames instead of
// overrunning one. A request is a struct the asker owns (an agent's member), linked into the
// queue, so the queue allocates nothing and has no limit on waiting requests.
//
// Work units: one node expanded by the search, or one cell looked at by string pulling.
// A start or goal on a blocked cell moves to the nearest open cell within 2 cells
// (Graph::nearestOpen); with none open the request ends as NoPath at once.

#pragma once

#include "duality/core/navigation/path_points.h"

enum class RequestState : uint8_t
{
    Idle,    // never asked, or cancelled
    Waiting, // in the queue
    Found,   // `points` holds the path
    NoPath,
};

struct NavigationRequest
{
    int start = 0, goal = 0;     // nodes; after Found, the goal actually searched for
    RequestState state = RequestState::Idle;
    PathPoints points;
    int expansions = 0;          // the search's, for the editor's preview and measurements
    NavigationRequest *next = nullptr;
};

template <class Graph>
class NavigationQueue
{
public:
    static constexpr int SNAP_RADIUS = 2;

    NavigationQueue(const Graph &graph, SearchMemory &memory) : graph_(&graph), memory_(&memory), search_(graph, memory) {}
    NavigationQueue(const NavigationQueue &) = delete;
    NavigationQueue &operator=(const NavigationQueue &) = delete;
    ~NavigationQueue() { clear(); }

    // Adds a request at the back (or keeps its place if already waiting, with new nodes).
    void submit(NavigationRequest &request, int start, int goal)
    {
        if (request.state == RequestState::Waiting && &request == head_ && active_)
            cancel(request); // its search is half done for the old nodes: start over at the back
        request.start = start, request.goal = goal;
        if (request.state == RequestState::Waiting)
            return;
        request.state = RequestState::Waiting;
        request.next = nullptr;
        (head_ ? tail_->next : head_) = &request;
        tail_ = &request;
    }

    // Takes a request out (an agent stopping or leaving the tree).
    void cancel(NavigationRequest &request)
    {
        if (request.state != RequestState::Waiting)
            return;
        request.state = RequestState::Idle;
        NavigationRequest **link = &head_;
        NavigationRequest *before = nullptr;
        while (*link && *link != &request)
            before = *link, link = &(*link)->next;
        if (!*link)
            return;
        if (&request == head_ && active_)
            release();
        *link = request.next;
        if (tail_ == &request)
            tail_ = before;
        request.next = nullptr;
    }

    // Ends every request (the grid changed size, or the region leaves).
    void clear()
    {
        while (head_)
            cancel(*head_);
    }

    // Spends up to `budget` units on the requests at the front; returns the units spent.
    int process(int budget)
    {
        const int given = budget;
        while (head_ && budget > 0)
        {
            if (!active_)
            {
                if (memory_->user && memory_->user != this)
                    break; // another region's search is half done: wait for it
                if (!startFront())
                    continue;
            }
            if (search_.status() == SearchStatus::Running)
            {
                const int before = search_.expansions();
                search_.step(budget);
                budget -= search_.expansions() - before;
                if (search_.status() == SearchStatus::Running)
                    break;
                if (search_.status() == SearchStatus::NoPath)
                {
                    finishFront(RequestState::NoPath);
                    continue;
                }
                pull_.begin(*graph_, search_, head_->points);
            }
            int spent = 0;
            const bool done = pull_.step(budget, spent);
            budget -= spent;
            if (done)
                finishFront(RequestState::Found);
        }
        return given - budget;
    }

    bool idle() const { return head_ == nullptr; }

private:
    // Snaps the front request's ends to open cells and starts its search; false if it ended.
    bool startFront()
    {
        NavigationRequest &r = *head_;
        const int start = graph_->nearestOpen(r.start, SNAP_RADIUS);
        const int goal = graph_->nearestOpen(r.goal, SNAP_RADIUS);
        if (start < 0 || goal < 0)
        {
            r.expansions = 0;
            popFront(RequestState::NoPath);
            return false;
        }
        r.goal = goal;
        memory_->user = this;
        active_ = true;
        search_.begin(start, goal);
        return true;
    }

    void finishFront(RequestState state)
    {
        head_->expansions = search_.expansions();
        release();
        popFront(state);
    }

    void popFront(RequestState state)
    {
        NavigationRequest &r = *head_;
        head_ = r.next;
        if (!head_)
            tail_ = nullptr;
        r.next = nullptr;
        r.state = state;
    }

    void release()
    {
        active_ = false;
        memory_->user = nullptr;
    }

    const Graph *graph_;
    SearchMemory *memory_;
    PathSearch<Graph> search_;
    StringPull<Graph> pull_;
    NavigationRequest *head_ = nullptr, *tail_ = nullptr;
    bool active_ = false; // the front request's search or string pulling is under way
};
