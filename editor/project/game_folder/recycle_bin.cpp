#include "editor/project/game_folder/recycle_bin.h"

#include "duality/asset_pipeline/project/utf8_path.h"

#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

bool hasRecycleBin()
{
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

bool moveToRecycleBin(const std::string &path, std::string &error)
{
#ifdef _WIN32
    // SHFileOperation takes a list of paths, each ended by a 0, the list by another.
    std::wstring wide = utf8Path(path).make_preferred().wstring();
    wide.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = wide.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    const int result = SHFileOperationW(&op);
    if (result != 0 || op.fAnyOperationsAborted)
    {
        error = "couldn't move it to the Recycle Bin (code " + std::to_string(result) + ")";
        return false;
    }
    return true;
#else
    std::error_code ec;
    std::filesystem::remove_all(utf8Path(path), ec);
    if (ec)
        error = ec.message();
    return !ec;
#endif
}
