// OutputPanel: the editor's log (OutputLog), newest at the bottom; it follows new
// lines unless scrolled up. A row per line: the time it arrived, then the text, coloured by
// editor/app/log_highlight (prefixes, build steps, file locations, quoted names). Rows alternate
// in shade; a warning's row is tinted amber and an error's red, its text in that colour.

#pragma once

#include "editor/app/output_log.h"

class OutputPanel
{
public:
    void draw(OutputLog &log);

private:
    size_t linesSeen_ = 0;
};
