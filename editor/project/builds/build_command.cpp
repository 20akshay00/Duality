// See build_command.h.

#include "editor/project/builds/build_command.h"

#include <algorithm>
#include <cctype>

std::string msysPath(const std::string &path)
{
    if (path.size() >= 2 && path[1] == ':' && std::isalpha(static_cast<unsigned char>(path[0])))
        return "/" + std::string(1, char(std::tolower(static_cast<unsigned char>(path[0])))) + path.substr(2);
    return path;
}

std::vector<std::string> gameBuildCommand(const std::string &engineFolder,
                                          const std::vector<std::string> &makeArguments,
                                          BuildHost host)
{
    std::vector<std::string> command;
    if (host == BuildHost::Windows)
    {
        // The script by its full path with Windows separators (cmd.exe doesn't take '/').
        std::string script = engineFolder + "/tools/build.cmd";
        std::replace(script.begin(), script.end(), '/', '\\');
        command = {"cmd.exe", "/c", script};
    }
    else
        command = {"make"};
    command.insert(command.end(), makeArguments.begin(), makeArguments.end());
    command.push_back("DUALITY=" + (host == BuildHost::Windows ? msysPath(engineFolder) : engineFolder));
    return command;
}
