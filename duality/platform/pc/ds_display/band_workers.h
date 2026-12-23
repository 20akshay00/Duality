// BandWorkers: the threads that draw a large picture in bands of rows (the editor's 3D view, 3D-12).
// They are made on the first run that needs them and kept, asleep between runs: making and joining
// a thread per band per pass cost about as much as a small picture's drawing. PC only, SDL-free.
//
// One run at a time, from one calling thread (the editor's main loop).

#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

class BandWorkers
{
public:
    BandWorkers() = default;
    ~BandWorkers();
    BandWorkers(const BandWorkers &) = delete;
    BandWorkers &operator=(const BandWorkers &) = delete;

    // Calls work(i) for every i in [0, count), returning when all are done: 0 on the calling thread,
    // the rest on the kept threads (more are made when count grows).
    template <typename Work> void run(int count, Work &&work)
    {
        if (count <= 1)
        {
            if (count == 1)
                work(0);
            return;
        }
        runErased(count, [](void *w, int i) { (*static_cast<std::remove_reference_t<Work> *>(w))(i); }, &work);
    }

private:
    void runErased(int count, void (*call)(void *, int), void *work);
    void loop(int index, uint64_t seen);

    std::vector<std::thread> threads_; // threads_[k] runs band k + 1
    std::mutex mutex_;
    std::condition_variable wake_, done_;
    void (*call_)(void *, int) = nullptr;
    void *work_ = nullptr;
    int count_ = 0;
    uint64_t generation_ = 0; // one more per run: a thread runs its band once per generation
    int pending_ = 0;         // bands of this run not yet done
    bool stopping_ = false;
};
