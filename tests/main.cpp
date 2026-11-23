// Test runner: runs every registered TEST, prints failures and a summary.
// Exit code 0 = all passed, 1 = something failed.

#include "tests/check.h"

#include <cstdio>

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

int main()
{
    int failedTests = 0;
    for (const test::TestCase &t : test::registry())
    {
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
    }

    size_t total = test::registry().size();
    if (failedTests == 0)
        std::printf("All %zu tests passed.\n", total);
    else
        std::printf("%d of %zu tests FAILED (%d failed checks).\n", failedTests, total, test::failures);
    return failedTests == 0 ? 0 : 1;
}
