// The PC host's lookup of a game's ROM files (platform/pc/exact_case_path.h): capitals count, as on the DS.

#include "duality/platform/pc/exact_case_path.h"
#include "tests/check.h"

#include <fstream>

namespace fs = std::filesystem;

TEST(exact_case_path_wants_the_names_own_capitals)
{
    const fs::path root = fs::temp_directory_path() / "duality_exact_case";
    fs::remove_all(root);
    fs::create_directories(root / "Letters");
    std::ofstream(root / "Letters" / "one.txt") << "x";

    CHECK(exactCasePath(root, "Letters/one.txt") == root / "Letters" / "one.txt");
    CHECK(exactCasePath(root, "Letters") == root / "Letters");
    CHECK(exactCasePath(root, "") == root);
    CHECK(!exactCasePath(root, "letters/one.txt"));
    CHECK(!exactCasePath(root, "Letters/One.txt"));
    CHECK(!exactCasePath(root, "Letters/two.txt"));
    CHECK(!exactCasePath(root, "../duality_exact_case/Letters/one.txt")); // nothing outside the folder
    CHECK(!exactCasePath(root / "missing", "one.txt"));
    fs::remove_all(root);
}
