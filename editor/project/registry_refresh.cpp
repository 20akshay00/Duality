#include "editor/project/registry_refresh.h"

#include "editor/document/utf8_path.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr auto SCAN_EVERY = std::chrono::milliseconds(500);
constexpr auto SETTLE = std::chrono::milliseconds(300); // an editor may write a file in steps

bool isSource(const fs::path &p)
{
    const std::string ext = p.extension().string();
    return ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".cc";
}

} // namespace

RegistryRefresh::~RegistryRefresh() { join(); }

void RegistryRefresh::join()
{
    if (worker_.joinable())
        worker_.join();
}

std::string RegistryRefresh::command()
{
#ifdef _WIN32
    return "build.cmd registry";
#else
    return "make registry";
#endif
}

void RegistryRefresh::watch(const std::string &projectFolder)
{
    folder_ = projectFolder;
    stamps_.clear();
    pending_ = false;
    if (!folder_.empty())
        scan(); // what's there now is what the last build saw
}

bool RegistryRefresh::scan()
{
    std::map<std::string, fs::file_time_type> now;
    std::error_code ec;
    const fs::path root = utf8Path(folder_ + "/source");
    if (fs::is_directory(root, ec))
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && isSource(it->path()))
                now[it->path().generic_string()] = it->last_write_time(ec);
    const bool changed = now != stamps_;
    stamps_ = std::move(now);
    return changed;
}

void RegistryRefresh::start()
{
    join(); // the last one has finished; collect its thread
    running_ = true;
    finished_ = false;
    const std::string folder = folder_;
    worker_ = std::thread([this, folder] {
#ifdef _WIN32
        // The script by its full path, with Windows separators (cmd.exe doesn't take '/'); it
        // changes to its own folder itself.
        std::string script = folder + "/build.cmd";
        for (char &ch : script)
            if (ch == '/')
                ch = '\\';
        const char *args[] = {"cmd.exe", "/c", script.c_str(), "registry", nullptr};
#else
        const char *args[] = {"make", "registry", nullptr};
#endif
        std::string output;
        int code = -1;
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder.c_str());
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, false);
        if (SDL_Process *process = SDL_CreateProcessWithProperties(props))
        {
            // Read what it writes until the process itself has ended. (Not until the pipe
            // closes, as SDL_ReadProcess does: a process the build's shell started can keep
            // its end of the pipe open after the build is over.)
            SDL_IOStream *out = SDL_GetProcessOutput(process);
            char buffer[4096];
            bool ended = false;
            while (true)
            {
                const size_t n = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0;
                output.append(buffer, n);
                if (n > 0)
                    continue;
                if (ended)
                    break; // ended, and nothing more to read
                ended = SDL_WaitProcess(process, false, &code);
                if (!ended)
                    SDL_Delay(20);
            }
            SDL_DestroyProcess(process);
        }
        else
            output = std::string("couldn't run ") + command() + ": " + SDL_GetError();
        SDL_DestroyProperties(props);
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            output_ = std::move(output);
            exitCode_ = code;
        }
        finished_ = true;
    });
}

RegistryRefresh::Event RegistryRefresh::poll(std::string &output)
{
    if (folder_.empty())
        return Event::None;
    const auto now = std::chrono::steady_clock::now();

    if (running_ && finished_)
    {
        running_ = false;
        join();
        std::lock_guard<std::mutex> lock(resultMutex_);
        output = output_;
        return exitCode_ == 0 ? Event::Succeeded : Event::Failed;
    }

    if (now - lastScan_ >= SCAN_EVERY)
    {
        lastScan_ = now;
        if (scan())
        {
            pending_ = true;
            changedAt_ = now;
        }
    }
    if (pending_ && !running_ && now - changedAt_ >= SETTLE)
    {
        pending_ = false;
        start();
        return Event::Started;
    }
    return Event::None;
}
