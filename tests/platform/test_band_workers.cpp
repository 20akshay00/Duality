// Tests for BandWorkers (platform/pc/ds_display/band_workers.h): the kept threads that draw a picture's
// bands run every band once per run, whatever the runs' sizes, and are done when run returns.

#include "duality/platform/pc/ds_display/band_workers.h"
#include "tests/check.h"

#include <atomic>
#include <vector>

TEST(band_workers_run_every_band_once_per_run)
{
    BandWorkers workers;
    // Growing, shrinking and growing again: threads made for a run take part in it, and threads
    // not needed sit the run out.
    for (int count : {1, 4, 16, 3, 0, 9, 16, 2})
    {
        std::vector<std::atomic<int>> runs(16);
        workers.run(count, [&](int i) { runs[size_t(i)]++; });
        for (int i = 0; i < 16; i++)
            CHECK(runs[size_t(i)].load() == (i < count ? 1 : 0));
    }
}

TEST(band_workers_are_done_when_run_returns)
{
    BandWorkers workers;
    std::vector<int> rows(1000, 0);
    for (int pass = 1; pass <= 50; pass++)
    {
        workers.run(8, [&](int band) {
            for (size_t y = size_t(band) * 125; y < size_t(band + 1) * 125; y++)
                rows[y] = pass;
        });
        bool all = true;
        for (int r : rows)
            all = all && r == pass;
        CHECK(all);
    }
}
