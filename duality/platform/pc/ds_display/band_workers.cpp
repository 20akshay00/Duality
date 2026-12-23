#include "duality/platform/pc/ds_display/band_workers.h"

BandWorkers::~BandWorkers()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    for (std::thread &t : threads_)
        t.join();
}

void BandWorkers::runErased(int count, void (*call)(void *, int), void *work)
{
    // A new thread waits for the generation after the current one: this run's. (Only this thread
    // changes generation_.)
    while (int(threads_.size()) < count - 1)
        threads_.emplace_back(&BandWorkers::loop, this, int(threads_.size()) + 1, generation_);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        call_ = call;
        work_ = work;
        count_ = count;
        pending_ = count - 1;
        generation_++;
    }
    wake_.notify_all();
    call(work, 0);
    std::unique_lock<std::mutex> lock(mutex_);
    done_.wait(lock, [this] { return pending_ == 0; });
}

void BandWorkers::loop(int index, uint64_t seen)
{
    for (;;)
    {
        void (*call)(void *, int);
        void *work;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || generation_ != seen; });
            if (stopping_)
                return;
            seen = generation_;
            if (index >= count_)
                continue; // not needed this run
            call = call_;
            work = work_;
        }
        call(work, index);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_--;
        }
        done_.notify_one();
    }
}
