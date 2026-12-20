#include "editor/project/game_folder/view_templates.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

// A relative path that stays inside its folder ("art/x.png", not "../x" or "/x").
bool staysInside(const std::string &path)
{
    const fs::path p = utf8Path(path);
    if (p.empty() || p.is_absolute() || p.has_root_name())
        return false;
    for (const fs::path &part : p)
        if (part == "..")
            return false;
    return true;
}

} // namespace

ViewTemplateFolder readViewTemplateFolder(const std::string &templateFolder, std::string &error)
{
    error.clear();
    const std::string listPath = templateFolder + "/template.json";
    std::string text;
    if (!readTextFile(listPath, text))
    {
        error = "no " + listPath;
        return {};
    }
    ViewTemplateFolder result;
    result.folder = templateFolder;
    std::vector<ViewTemplate> &views = result.views;
    try
    {
        const json doc = json::parse(text, nullptr, true, true); // allow comments
        result.menu = doc.at("menu").get<std::string>();
        for (const json &v : doc.at("views"))
        {
            ViewTemplate view;
            view.name = v.at("name").get<std::string>();
            view.description = v.value("description", "");
            view.scene = v.at("scene").get<std::string>();
            view.files = v.at("files").get<std::vector<std::string>>();
            for (const std::string &file : view.files)
            {
                if (!staysInside(file))
                {
                    error = listPath + ": '" + view.name + "' lists a path outside its folder: " + file;
                    return {};
                }
                if (!fs::is_regular_file(utf8Path(templateFolder + "/" + file)))
                {
                    error = listPath + ": '" + view.name + "' lists a missing file: " + file;
                    return {};
                }
            }
            views.push_back(std::move(view));
        }
    }
    catch (const json::exception &e)
    {
        error = listPath + ": " + e.what();
        return {};
    }
    return result;
}

std::vector<ViewTemplateFolder> readViewTemplateFolders(const std::string &templatesRoot,
                                                        std::vector<std::string> &errors)
{
    std::vector<ViewTemplateFolder> folders;
    std::error_code ec;
    for (const fs::directory_entry &entry : fs::directory_iterator(utf8Path(templatesRoot), ec))
    {
        if (!entry.is_directory() || !fs::is_regular_file(entry.path() / "template.json"))
            continue;
        std::string error;
        ViewTemplateFolder folder =
            readViewTemplateFolder(templatesRoot + "/" + utf8Text(entry.path().filename()), error);
        if (error.empty())
            folders.push_back(std::move(folder));
        else
            errors.push_back(error);
    }
    if (ec)
        errors.push_back(templatesRoot + ": " + ec.message());
    std::sort(folders.begin(), folders.end(),
              [](const ViewTemplateFolder &a, const ViewTemplateFolder &b) { return a.menu < b.menu; });
    return folders;
}

ViewTemplateCopy copyViewTemplate(const ViewTemplate &view, const std::string &templateFolder,
                                  const std::string &projectFolder)
{
    ViewTemplateCopy result;
    for (const std::string &file : view.files)
    {
        const fs::path to = utf8Path(projectFolder + "/" + file);
        std::error_code ec;
        if (fs::exists(to, ec))
        {
            result.kept.push_back(file);
            continue;
        }
        fs::create_directories(to.parent_path(), ec);
        if (!ec)
            fs::copy_file(utf8Path(templateFolder + "/" + file), to, ec);
        if (ec)
            result.errors.push_back(file + ": " + ec.message());
        else
            result.copied.push_back(file);
    }
    return result;
}
