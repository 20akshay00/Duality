// Tests for the files an engine limit reaches (duality/asset_pipeline/source_code/limit_reach.h).

#include "duality/asset_pipeline/source_code/limit_reach.h"
#include "tests/check.h"

namespace {

using Paths = std::set<std::string>;

const std::map<std::string, std::string> FILES = {
    {"duality/core/memory/engine_limits.h", "#define DL_LABELS_DEFAULT 128\n#ifndef DL_LABELS\n"
                                            "#define DL_LABELS DL_LABELS_DEFAULT\n#endif\n"
                                            "#define DL_LABEL_BYTES (DL_LABELS * 4)\n"
                                            "#define DL_TWEENS 32\n"},
    {"duality/label.h", "#include \"duality/core/memory/engine_limits.h\"\nchar text[DL_LABELS];\n"},
    {"duality/label.cpp", "#include \"duality/label.h\"\n"},
    {"duality/keyboard.h", "#pragma once\n  #  include \"label.h\" // the same folder\n"},
    {"duality/keyboard.cpp", "#include <duality/keyboard.h>\r\n"},
    {"duality/bytes.cpp", "int n = DL_LABEL_BYTES;\n"},
    {"duality/tween.cpp", "#include \"duality/core/memory/engine_limits.h\" // not DL_LABELS\nint t = DL_TWEENS;\n"},
    {"duality/other.cpp", "  // DL_LABELS is a limit\nint a; // DL_LABELS\nint d = DL_LABELS_DEFAULT, x = MY_DL_LABELS;\n"},
};

} // namespace

TEST(limit_reach_follows_includes_and_derived_macros)
{
    CHECK(filesReachedByLimits(FILES, {"DL_LABELS"}) ==
          Paths({"duality/label.h", "duality/label.cpp", "duality/keyboard.h", "duality/keyboard.cpp",
                 "duality/bytes.cpp"}));
    CHECK(filesReachedByLimits(FILES, {"DL_TWEENS"}) == Paths({"duality/tween.cpp"}));
    CHECK(filesReachedByLimits(FILES, {}).empty());
}

TEST(limit_reach_takes_every_file_when_in_doubt)
{
    CHECK(filesReachedByLimits(FILES, {"DL_UNKNOWN"}).size() == FILES.size() - 1); // all but engine_limits.h
    auto files = FILES;
    files["duality/skipped.cpp"] = "#if 0\n#include \"duality/label.h\"\n#endif\n";
    files["duality/quoted.cpp"] = "f(\"http://x\", DL_LABELS);\n";
    const Paths reached = filesReachedByLimits(files, {"DL_LABELS"});
    CHECK(reached.count("duality/skipped.cpp") && reached.count("duality/quoted.cpp"));
}
