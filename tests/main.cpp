// Test runner: runs every registered TEST, prints failures and a summary.
// Exit code 0 = all passed, 1 = something failed. `--slowest N` also lists the N slowest tests.

#include "tests/check.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace test {

namespace {
int failures = 0;
int failuresInCurrentTest = 0;
const char *currentTest = "";
} // namespace

std::vector<TestCase> &registry()
{
    // A function-local static is created on first use, so it already exists
    // when the first Registrar runs, whatever order static objects start in.
    static std::vector<TestCase> tests;
    return tests;
}

void fail(const char *file, int line, const std::string &what)
{
    failures++;
    failuresInCurrentTest++;
    std::printf("  FAIL [%s] %s:%d: %s\n", currentTest, file, line, what.c_str());
}

} // namespace test

int main(int argc, char **argv)
{
    const int slowest = argc == 3 && std::strcmp(argv[1], "--slowest") == 0 ? std::atoi(argv[2]) : 0;
    std::vector<std::pair<double, const char *>> millis; // each test's time, for --slowest
    int failedTests = 0;
    for (const test::TestCase &t : test::registry())
    {
        const auto start = std::chrono::steady_clock::now();
        test::currentTest = t.name;
        test::failuresInCurrentTest = 0;
        try
        {
            t.fn();
        }
        catch (const test::Panic &p)
        {
            test::fail("<test>", 0, "unexpected panic: " + p.message);
        }
        if (test::failuresInCurrentTest > 0)
            failedTests++;
        millis.emplace_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
                            t.name);
    }
    std::sort(millis.begin(), millis.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (int i = 0; i < slowest && i < int(millis.size()); i++)
        std::printf("  %8.1f ms  %s\n", millis[size_t(i)].first, millis[size_t(i)].second);

    size_t total = test::registry().size();
    if (failedTests == 0)
        std::printf("All %zu tests passed.\n", total);
    else
        std::printf("%d of %zu tests FAILED (%d failed checks).\n", failedTests, total, test::failures);
    return failedTests == 0 ? 0 : 1;
}
