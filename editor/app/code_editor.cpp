#include "editor/app/code_editor.h"

#include "editor/project/builds/run_process.h"

#include <sstream>

namespace {

std::string replaced(std::string text, const std::string &what, const std::string &with)
{
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size()))
        text.replace(at, what.size(), with);
    return text;
}

std::string fill(const std::string &text, const std::string &file, int line)
{
    return replaced(replaced(text, "{file}", file), "{line}", std::to_string(line));
}

} // namespace

CodeEditor::~CodeEditor() { join(); }

void CodeEditor::join()
{
    if (worker_.joinable())
        worker_.join();
}

std::string CodeEditor::commandLine(const std::string &command, const Location &at)
{
#ifdef _WIN32
    // Windows separators, and quotes in case of spaces: "C:\games\my game\source\hero.h":12
    // is one argument to the programs cmd.exe starts.
    std::string file = at.file;
    for (char &ch : file)
        if (ch == '/')
            ch = '\\';
    return fill(command, "\"" + file + "\"", at.line);
#else
    return fill(command, at.file, at.line);
#endif
}

void CodeEditor::open(const std::string &command, std::vector<Location> files)
{
    join(); // the last one has finished (they take a moment), or will soon
    finished_ = false;
    worker_ = std::thread([this, command, files = std::move(files)] {
        for (const Location &at : files)
        {
            const std::string line = commandLine(command, at);
#ifdef _WIN32
            // /s: cmd.exe takes what's between the outer quotes as it is; /d: no AutoRun.
            const ProcessResult run = runProcess({"cmd.exe"}, "cmd.exe /d /s /c \"" + line + "\"", "");
#else
            // Split at spaces, then filled in: a path with spaces stays one argument.
            std::vector<std::string> args;
            std::istringstream words(command);
            std::string word;
            while (words >> word)
                args.push_back(fill(word, at.file, at.line));
            const ProcessResult run = runProcess(args, "", "");
#endif
            if (!run.started || run.exitCode != 0)
            {
                std::string output = run.output;
                while (!output.empty() && (output.back() == '\n' || output.back() == '\r'))
                    output.pop_back();
                std::lock_guard<std::mutex> lock(errorsMutex_);
                errors_.push_back("The code editor command failed: " + line + (output.empty() ? "" : "\n" + output) +
                                  "\n(Edit > Code editor command sets it.)");
                break;
            }
        }
        finished_ = true;
    });
}

std::vector<std::string> CodeEditor::poll()
{
    if (finished_)
        join();
    std::lock_guard<std::mutex> lock(errorsMutex_);
    std::vector<std::string> out;
    out.swap(errors_);
    return out;
}
