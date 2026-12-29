// See frames_history.h.

#include "dsi_link/send/frames_history.h"

namespace dsi_link {

void FramesHistory::add(const FramesReport &report)
{
    reports_[next_] = report;
    next_ = (next_ + 1) % SECONDS;
    if (count_ < SECONDS)
        count_++;
}

} // namespace dsi_link
