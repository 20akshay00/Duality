// Save storage on the DS and DSi (platform.h; docs/save-data.html).
// Step 9a: not yet mounted (step 9b: BlocksDS's FAT, <drive>/data/NAME/), so
// games run without saving.

#include "duality/platform/platform.h"

namespace platform {

bool storageAvailable() { return false; }
int readFile(const char *, uint8_t *, int) { return -1; }
bool writeFile(const char *, const uint8_t *, int) { return false; }
bool renameFile(const char *, const char *) { return false; }
bool removeFile(const char *) { return false; }

} // namespace platform
