// Tests for the count of engine files a build compiles (editor/project/builds/engine_compile_progress.h).

#include "editor/project/builds/engine_compile_progress.h"
#include "tests/check.h"

TEST(engine_compile_progress_counts_engine_files_only)
{
    EngineCompileProgress p;
    p.read("  ENGINE  40 engine files to compile (...)\n"
           "  HOSTCXX [duality] duality/core/hash.cpp\n  HOSTCC  [duality] third_party/cgltf/cgltf.c\r\n"
           "  PCCXX   [imgui] imgui.cpp\n  CXX     [inkcpp] x.cpp\n"
           "  HOSTCXX source/walker.h\n  HOSTLD  [duality] dlproject.exe\n  DLSCENE scenes/a.scene.json\n"
           "source/walker.h:3:1: error: CXX [x]\n");
    CHECK(p.total() == 40 && p.compiled() == 4 && p.text() == "4/40");
}

TEST(engine_compile_progress_takes_output_cut_anywhere)
{
    const std::string output = "  ENGINE  25 engine files to compile\n  CXX     [duality] a.cpp\n  CXX     [duality] b.cpp\n";
    EngineCompileProgress p;
    for (const char c : output)
        p.read(std::string_view(&c, 1));
    CHECK(p.text() == "2/25");
}

TEST(engine_compile_progress_says_nothing_without_an_announcement)
{
    EngineCompileProgress p;
    p.read("  CXX     [duality] a.cpp\n");
    CHECK(p.text().empty() && p.compiled() == 1);
}

TEST(engine_compile_progress_starts_over_with_make)
{
    EngineCompileProgress p;
    p.read("  ENGINE  30 engine files\n  CXX [duality] a.cpp\n  ENGINE  50 engine files\n  CXX [duality] a.cpp\n");
    CHECK(p.text() == "1/50");
}
