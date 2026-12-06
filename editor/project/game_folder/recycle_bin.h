// moveToRecycleBin: the FileSystem panel's Delete. On Windows the file or folder goes to
// the Recycle Bin (it can be restored from there); elsewhere it is deleted (the panel asks
// first, and says which).

#pragma once

#include <string>

// `path`: whole, UTF-8. False, with `error`, if it couldn't.
bool moveToRecycleBin(const std::string &path, std::string &error);

// Whether deleting goes to a recycle bin here (for the question the panel asks).
bool hasRecycleBin();
