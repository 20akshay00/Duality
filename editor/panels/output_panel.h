// OutputPanel: the editor's log (OutputLog), newest at the bottom; it follows new
// lines unless scrolled up. Errors in the identity's red, warnings in amber.

#pragma once

#include "editor/app/output_log.h"

class OutputPanel
{
public:
    void draw(OutputLog &log);

private:
    size_t linesSeen_ = 0;
};
