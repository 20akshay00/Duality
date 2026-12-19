#include "editor/canvas/preview/preview_language.h"

#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/translation/string_table.h"
#include "editor/canvas/preview/preview_platform.h"

#include <algorithm>
#include <map>

bool PreviewLanguage::sync(const StringTable *table, uint32_t revision, const std::string &code,
                           std::vector<std::string> &problems)
{
    std::string wanted;
    if (table && !table->languages.empty())
        wanted = std::find(table->languages.begin(), table->languages.end(), code) != table->languages.end()
                     ? code
                     : table->languages[0];
    if (!table && !hadTable_)
        return false;
    if (table && hadTable_ && revision == revision_ && wanted == language_)
        return false;
    revision_ = revision;
    language_ = wanted;
    hadTable_ = table != nullptr;

    std::map<std::string, std::vector<uint8_t>> files;
    if (table)
    {
        StringFiles built;
        std::vector<std::string> errors, warnings; // empty cells' warnings are the Strings panel's to show
        if (buildStringFiles(*table, built, errors, warnings))
        {
            files["strings/languages.bin"] = std::move(built.languages);
            for (auto &[language, bytes] : built.tables)
                files["strings/" + language + ".bin"] = std::move(bytes);
        }
        else
            problems.insert(problems.end(), errors.begin(), errors.end());
    }
    preview_platform::setRomFiles(std::move(files));
    try
    {
        translation::init(); // forgets the old table (labels look their keys up again) and reads the new
        if (!language_.empty() && translation::setLanguage(language_.c_str()))
            translation::applyLanguageChange();
    }
    catch (const EnginePanic &panic) // a table the engine refuses: the preview shows the keys
    {
        problems.push_back(panic.what());
        preview_platform::setRomFiles({});
        translation::reset();
    }
    return true;
}
