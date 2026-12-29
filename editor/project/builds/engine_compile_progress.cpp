#include "editor/project/builds/engine_compile_progress.h"

#include <algorithm>
#include <charconv>

void EngineCompileProgress::read(std::string_view output)
{
    partial_.append(output);
    size_t start = 0;
    for (size_t end; (end = partial_.find('\n', start)) != std::string::npos; start = end + 1)
        readLine(std::string_view(partial_).substr(start, end - start));
    partial_.erase(0, start);
}

void EngineCompileProgress::readLine(std::string_view line)
{
    const size_t first = line.find_first_not_of(' ');
    if (first == 0 || first == std::string_view::npos)
        return; // the build's own lines are indented; a compiler's messages aren't
    line.remove_prefix(first);
    const size_t tagEnd = line.find(' ');
    if (tagEnd == std::string_view::npos)
        return;
    const std::string_view tag = line.substr(0, tagEnd);
    line.remove_prefix(std::min(line.find_first_not_of(' ', tagEnd), line.size()));
    if (tag == "ENGINE")
    {
        // Again when make starts over (it does after rewriting build/project.mk): the last one counts.
        int count = 0;
        if (std::from_chars(line.data(), line.data() + line.size(), count).ec == std::errc())
        {
            total_ = count;
            compiled_ = 0;
        }
    }
    else if ((tag.ends_with("CXX") || tag.ends_with("CC")) && line.starts_with('['))
        compiled_++;
}

int EngineCompileProgress::compiled() const { return total_ > 0 ? std::min(compiled_, total_) : compiled_; }

std::string EngineCompileProgress::text() const
{
    return total_ > 0 ? std::to_string(compiled()) + "/" + std::to_string(total_) : std::string();
}
