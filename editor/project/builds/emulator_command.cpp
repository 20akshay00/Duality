#include "editor/project/builds/emulator_command.h"

std::vector<std::string> emulatorCommand(const EmulatorEntry &emulator, const std::string &rom)
{
    const std::string &arguments = emulator.arguments.empty() ? DEFAULT_EMULATOR_ARGUMENTS : emulator.arguments;
    std::vector<std::string> words;
    std::string word;
    bool inWord = false, quoted = false;
    for (char c : arguments)
    {
        if (c == '"')
        {
            quoted = !quoted;
            inWord = true; // "" is an empty word, not nothing
        }
        else if (c == ' ' && !quoted)
        {
            if (inWord)
                words.push_back(word);
            word.clear();
            inWord = false;
        }
        else
        {
            word += c;
            inWord = true;
        }
    }
    if (inWord)
        words.push_back(word);

    std::vector<std::string> command = {emulator.path};
    const std::string token = "{rom}";
    for (std::string &w : words)
    {
        for (size_t at = w.find(token); at != std::string::npos; at = w.find(token, at + rom.size()))
            w.replace(at, token.size(), rom);
        command.push_back(w);
    }
    return command;
}

const EmulatorEntry *findEmulator(const std::vector<EmulatorEntry> &emulators, const std::string &name)
{
    for (const EmulatorEntry &e : emulators)
        if (e.name == name)
            return &e;
    return emulators.empty() ? nullptr : &emulators.front();
}

std::string emulatorNameProblem(const std::vector<EmulatorEntry> &emulators, size_t index, const std::string &name)
{
    if (name.find_first_not_of(' ') == std::string::npos)
        return "An emulator needs a name.";
    for (size_t i = 0; i < emulators.size(); i++)
        if (i != index && emulators[i].name == name)
            return "Another emulator is called " + name + ".";
    return "";
}
