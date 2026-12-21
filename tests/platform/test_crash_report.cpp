// A crash report's text, built without the C library inside a crash handler
// (duality/platform/pc/crash_report/crash_text.h, crash_report.h).

#include "duality/platform/pc/crash_report/crash_report.h"
#include "tests/check.h"

#include <string>

TEST(crash_text_numbers)
{
    CrashText text;
    text.text("a ").hex(0x7ff6a123u).text(" ").decimal(0).text(" ").decimal(18446744073709551615ull);
    CHECK(std::string(text.data()) == "a 0x000000007ff6a123 0 18446744073709551615");
    text.clear();
    CHECK(text.size() == 0 && std::string(text.data()).empty());
}

TEST(crash_text_stops_at_capacity)
{
    CrashText text;
    const std::string line(1000, 'x');
    for (int i = 0; i < 10; ++i)
        text.text(line.c_str());
    CHECK(text.size() == CrashText::CAPACITY);
    CHECK(std::string(text.data()).size() == CrashText::CAPACITY); // still terminated
}

TEST(crash_report_layout)
{
    const std::uint64_t frames[] = {0x140001234, 0x140005678};
    CrashFacts facts;
    facts.program = "duality editor";
    facts.version = "v0.3-2-gabc1234";
    facts.system = "Windows";
    facts.what = "EXCEPTION_ACCESS_VIOLATION (invalid memory access)";
    facts.crashAddress = 0x140001234;
    facts.hasFaultAddress = true;
    facts.faultAddress = 0;
    facts.loadAddress = 0x140000000;
    facts.secondsAfterStart = 12;
    facts.frames = frames;
    facts.frameCount = 2;
    CrashText text;
    formatCrashReport(facts, text);
    CHECK(std::string(text.data()) == "duality crash report\n"
                                      "program: duality editor\n"
                                      "version: v0.3-2-gabc1234\n"
                                      "system: Windows\n"
                                      "crash: EXCEPTION_ACCESS_VIOLATION (invalid memory access)\n"
                                      "crash address: 0x0000000140001234\n"
                                      "fault address: 0x0000000000000000\n"
                                      "seconds after start: 12\n"
                                      "load address: 0x0000000140000000\n"
                                      "frames:\n"
                                      "0x0000000140001234\n"
                                      "0x0000000140005678\n");

    // Without a version, a crash address or a fault address, those lines are left out.
    CrashFacts bare;
    bare.what = "SIGABRT";
    CrashText short_;
    formatCrashReport(bare, short_);
    const std::string s = short_.data();
    CHECK(s.find("version:") == std::string::npos);
    CHECK(s.find("crash address:") == std::string::npos);
    CHECK(s.find("fault address:") == std::string::npos);
    CHECK(s.find("frames:\n") != std::string::npos);
}
