// The editor's log file: its lines and the old logs moved along at each start
// (editor/output_log/log_file.h).

#include "editor/output_log/log_file.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

void write(const fs::path &path, const std::string &text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

fs::path freshFolder(const char *name)
{
    const fs::path root = fs::temp_directory_path() / name;
    fs::remove_all(root);
    return root / "logs";
}

} // namespace

TEST(log_file_names)
{
    CHECK(LogFile::fileName(0) == "editor.log");
    CHECK(LogFile::fileName(1) == "editor.1.log");
    CHECK(LogFile::fileName(LogFile::OLD_LOGS) == "editor.4.log");
}

TEST(log_file_first_start_makes_the_folder_and_writes_lines)
{
    const fs::path logs = freshFolder("dl_log_file_first");
    LogFile file;
    CHECK(file.open(logs, "duality editor v1, Windows, started 2026-12-21 14:03:00").empty());
    CHECK(file.isOpen());
    file.write(LogLevel::Info, 14 * 3600 + 3 * 60 + 7, "Opened Hinge");
    file.write(LogLevel::Warning, 9, "a warning");
    file.write(LogLevel::Error, -1, "no time");
    // Flushed line by line: the file holds them while it's still open.
    CHECK(read(logs / "editor.log") == "duality editor v1, Windows, started 2026-12-21 14:03:00\n"
                                       "14:03:07 info     Opened Hinge\n"
                                       "00:00:09 warning  a warning\n"
                                       "error    no time\n");
    CHECK(!fs::exists(logs / "editor.1.log"));
}

TEST(log_file_moves_one_old_log_along)
{
    const fs::path logs = freshFolder("dl_log_file_one");
    write(logs / "editor.log", "last session\n");
    LogFile file;
    CHECK(file.open(logs, "new").empty());
    CHECK(read(logs / "editor.log") == "new\n");
    CHECK(read(logs / "editor.1.log") == "last session\n");
    CHECK(!fs::exists(logs / "editor.2.log"));
}

TEST(log_file_keeps_four_old_logs)
{
    const fs::path logs = freshFolder("dl_log_file_five");
    write(logs / "editor.log", "0\n");
    for (int age = 1; age <= LogFile::OLD_LOGS; age++)
        write(logs / LogFile::fileName(age), std::to_string(age) + "\n");
    LogFile file;
    CHECK(file.open(logs, "new").empty());
    CHECK(read(logs / "editor.log") == "new\n");
    for (int age = 1; age <= LogFile::OLD_LOGS; age++) // each one older; the oldest ("4") is gone
        CHECK(read(logs / LogFile::fileName(age)) == std::to_string(age - 1) + "\n");
    CHECK(!fs::exists(logs / "editor.5.log"));
}

TEST(log_file_in_a_folder_that_cant_be_made_says_why)
{
    const fs::path logs = freshFolder("dl_log_file_blocked");
    write(logs, "a file where the folder should be");
    LogFile file;
    const std::string problem = file.open(logs, "first");
    CHECK(problem.find("can't make the folder") != std::string::npos);
    CHECK(!file.isOpen());
    file.write(LogLevel::Info, 0, "goes nowhere"); // no crash, nothing written
    CHECK(read(logs) == "a file where the folder should be");
}
