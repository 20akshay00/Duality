// Minimal test framework for the PC test build (tools/test.cmd).
//
//   TEST(name) { ... }           defines a test; it registers itself before main()
//   CHECK(cond)                  records a failure (with file:line) if cond is false
//   CHECK_PANICS(statement)      checks that the statement hits a DL_ASSERT / DL_PANIC
//
// Self-registration: TEST(name) defines a static object whose constructor adds
// the test to a list. Static objects are constructed before main() runs, so
// main() just walks the list; there is no list of tests to maintain by hand.
// (The engine's type registry, step 1d, will use the same trick.)

#pragma once

#include <string>
#include <vector>

namespace test {

using TestFn = void (*)();

struct TestCase
{
    const char *name;
    TestFn fn;
};

std::vector<TestCase> &registry();

struct Registrar
{
    Registrar(const char *name, TestFn fn) { registry().push_back({name, fn}); }
};

void fail(const char *file, int line, const std::string &what);

// What core::panic throws in the PC test build (tests/host_platform.cpp).
struct Panic
{
    std::string message;
};

} // namespace test

#define TEST(name)                                                  \
    static void test_##name();                                      \
    static test::Registrar registrar_##name(#name, test_##name);    \
    static void test_##name()

#define CHECK(cond)                                                 \
    do                                                              \
    {                                                               \
        if (!(cond))                                                \
            test::fail(__FILE__, __LINE__, "CHECK(" #cond ")");     \
    } while (0)

#define CHECK_PANICS(statement)                                                     \
    do                                                                              \
    {                                                                               \
        bool panicked_ = false;                                                     \
        try                                                                         \
        {                                                                           \
            statement;                                                              \
        }                                                                           \
        catch (const test::Panic &)                                                 \
        {                                                                           \
            panicked_ = true;                                                       \
        }                                                                           \
        if (!panicked_)                                                             \
            test::fail(__FILE__, __LINE__, "expected a panic from: " #statement);   \
    } while (0)
