// See frames_history.h.

#include "remote_run/frames_history.h"

namespace remote {

void FramesHistory::add(const FramesReport &report)
{
    reports_[next_] = report;
    next_ = (next_ + 1) % SECONDS;
    if (count_ < SECONDS)
        count_++;
}

} // namespace remote
