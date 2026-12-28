#include "duality/asset_pipeline/project/screen_plan_file.h"

#include "duality/core/hash.h"

namespace {
const char *const ROLE_NAMES[LAYER_ROLE_COUNT] = {"Off", "Debug", "Labels", "Image", "Bitmap", "3D", "Camera"};

// The structural rules only (which BG takes which role): what fits depends on the VRAM recipe
// and the screen, which the converter checks (scene_converter.cpp).
// (3D on BG2 too: dual-screen 3D's sub engine; the recipe's own check comes later.)
constexpr EngineVram ANY_ENGINE{128 * 1024, 128 * 1024, 0x0F, true, true, false, true, true};
} // namespace

const char *roleName(LayerRole role) { return ROLE_NAMES[int(role)]; }

bool parseScreenPlan(const nlohmann::ordered_json &value, ScreenPlanSpec &out, std::string &error)
{
    out = {};
    if (!value.is_object())
    {
        error = "\"screenPlan\" is like { \"BG0\": \"Off\", \"BG2\": \"Image Sky\" }";
        return false;
    }
    for (auto it = value.begin(); it != value.end(); ++it)
    {
        const std::string &key = it.key();
        const int bg = key.size() == 3 && key[0] == 'B' && key[1] == 'G' && key[2] >= '0' && key[2] <= '3' ? key[2] - '0'
                                                                                                          : -1;
        if (bg < 0)
        {
            error = "unknown layer \"" + key + "\" in \"screenPlan\" (BG0, BG1, BG2, BG3)";
            return false;
        }
        if (!it.value().is_string())
        {
            error = key + ": \"Off\", \"Debug\", \"Labels\", \"Image NAME\", \"Bitmap NAME\", \"Camera NAME\" or \"3D\"";
            return false;
        }
        const std::string text = it.value().get<std::string>();
        const size_t space = text.find(' ');
        const std::string role = text.substr(0, space), name = space == std::string::npos ? "" : text.substr(space + 1);
        int found = -1;
        for (int r = 0; r < LAYER_ROLE_COUNT; r++)
            if (role == ROLE_NAMES[r])
                found = r;
        if (found < 0)
        {
            error = key + ": unknown role \"" + role + "\" (Off, Debug, Labels, Image, Bitmap, Camera, 3D)";
            return false;
        }
        const LayerRole r = LayerRole(found);
        const bool named = roleHasName(r);
        if (named && name.empty())
        {
            error = key + ": " + (r == LayerRole::Image ? "an " : "a ") + role + " layer needs a name (\"" + role + " Sky\"): nodes say it in `layer`";
            return false;
        }
        if (!named && !name.empty())
        {
            error = key + ": a " + role + " layer has no name";
            return false;
        }
        out.roles[bg] = r;
        out.names[bg] = name;
    }
    const VramLayout layout = layoutVram(toScreenPlan(out), ANY_ENGINE);
    if (!layout.ok())
    {
        error = std::string("\"screenPlan\": ") + layout.problem;
        return false;
    }
    return true;
}

nlohmann::ordered_json screenPlanJson(const ScreenPlanSpec &spec)
{
    nlohmann::ordered_json out = nlohmann::ordered_json::object();
    for (int bg = 0; bg < BG_COUNT; bg++)
    {
        std::string text = ROLE_NAMES[int(spec.roles[bg])];
        if (!spec.names[bg].empty())
            text += " " + spec.names[bg];
        out["BG" + std::to_string(bg)] = text;
    }
    return out;
}

ScreenPlan toScreenPlan(const ScreenPlanSpec &spec)
{
    ScreenPlan p;
    for (int bg = 0; bg < BG_COUNT; bg++)
    {
        p.roles[bg] = spec.roles[bg];
        p.names[bg] = spec.names[bg].empty() ? 0 : core::hashName(spec.names[bg].c_str());
    }
    return p;
}
