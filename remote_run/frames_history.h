// FramesHistory: the last minute of a watched DSi's Frames reports (remote_run/protocol.h, one a
// second), for the editor's DSi panel (docs/learning/remote-run.html, step R5). Plain C++ (tests/remote_run).

#pragma once

#include "remote_run/protocol.h"

#include <array>

namespace remote {

class FramesHistory
{
public:
    static constexpr int SECONDS = 60;

    void add(const FramesReport &report); // the newest; the oldest goes when full
    void clear() { count_ = 0; }          // a new program started
    int count() const { return count_; }
    // 0 is the oldest kept, count() - 1 the newest.
    const FramesReport &at(int i) const { return reports_[(next_ + SECONDS - count_ + i) % SECONDS]; }

private:
    std::array<FramesReport, SECONDS> reports_ = {};
    int next_ = 0; // where the next report goes
    int count_ = 0;
};

} // namespace remote
