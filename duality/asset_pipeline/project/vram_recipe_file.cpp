#include "duality/asset_pipeline/project/vram_recipe_file.h"

bool parseVramRecipe(const nlohmann::ordered_json &value, VramRecipe &out, std::string &error)
{
    out = VramRecipe{};
    if (value.is_string())
    {
        const std::string name = value.get<std::string>();
        std::string names;
        for (int i = 0; i < BUILT_IN_RECIPE_COUNT; i++)
        {
            if (name == builtInRecipes()[i].name)
            {
                out = builtInRecipes()[i].recipe;
                return true;
            }
            names += std::string(i ? ", " : "") + builtInRecipes()[i].name;
        }
        error = "\"vramRecipe\": no built-in recipe \"" + name + "\" (" + names + ", or an object of banks)";
        return false;
    }
    if (!value.is_object())
    {
        error = "\"vramRecipe\" is a built-in recipe's name (\"3D\") or banks: { \"A\": \"Textures 0\", ... }";
        return false;
    }
    for (auto it = value.begin(); it != value.end(); ++it)
    {
        const std::string &key = it.key();
        const int bank = key.size() == 1 && key[0] >= 'A' && key[0] <= 'I' ? key[0] - 'A' : -1;
        if (bank < 0)
        {
            error = "\"vramRecipe\": unknown bank \"" + key + "\" (A to I)";
            return false;
        }
        if (!it.value().is_string())
        {
            error = "\"vramRecipe\": bank " + key + " is \"USE\" or \"USE OFFSET\" (\"Textures 1\")";
            return false;
        }
        const std::string text = it.value().get<std::string>();
        const size_t space = text.find(' ');
        const std::string use = text.substr(0, space);
        const std::string offset = space == std::string::npos ? "0" : text.substr(space + 1);
        int found = -1;
        for (int u = 0; u < BANK_USE_COUNT; u++)
            if (use == bankUseName(BankUse(u)))
                found = u;
        if (found < 0)
        {
            std::string uses;
            for (int u = 0; u < BANK_USE_COUNT; u++)
                uses += std::string(u ? ", " : "") + bankUseName(BankUse(u));
            error = "\"vramRecipe\": bank " + key + ": unknown use \"" + use + "\" (" + uses + ")";
            return false;
        }
        if (offset.size() != 1 || offset[0] < '0' || offset[0] > '3')
        {
            error = "\"vramRecipe\": bank " + key + ": the offset is 0, 1, 2 or 3, not \"" + offset + "\"";
            return false;
        }
        out.banks[bank] = BankSetting{BankUse(found), uint8_t(offset[0] - '0')};
    }
    char why[200];
    if (recipeProblem(out, why, int(sizeof why)))
    {
        error = std::string("\"vramRecipe\": ") + why;
        return false;
    }
    return true;
}

nlohmann::ordered_json vramRecipeJson(const VramRecipe &recipe)
{
    if (const char *name = builtInRecipeName(recipe))
        return name;
    nlohmann::ordered_json out = nlohmann::ordered_json::object();
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        const BankSetting &s = recipe.banks[b];
        if (s.use == BankUse::Off)
            continue;
        std::string text = bankUseName(s.use);
        if (s.offset)
            text += " " + std::to_string(s.offset);
        out[std::string(1, bankLetter(b))] = text;
    }
    return out;
}

std::string vramRecipeLabel(const VramRecipe &recipe)
{
    const char *name = builtInRecipeName(recipe);
    return name ? name : "custom";
}

std::string planProblem(const ScreenPlan &plan, const VramRecipe &recipe, Engine engine)
{
    const VramLayout layout = layoutVram(plan, assignVram(recipe).engines[int(engine)]);
    return layout.ok() ? "" : layout.problem;
}
