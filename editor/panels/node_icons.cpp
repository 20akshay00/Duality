#include "editor/panels/node_icons.h"

#include "editor/project/type_catalog.h"

#include <cmath>
#include <cstring>
#include <map>

namespace {

constexpr ImU32 rgb(unsigned hex) { return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, 0xFF); }

// The families' colours (the identity's dark theme).
constexpr ImU32 F_2D = rgb(0x57d4e5), F_BODY = rgb(0xa7e06a), F_GUI = rgb(0xf2c55c), F_AUDIO = rgb(0xb99cff),
                F_NODE = rgb(0xa29dae);
constexpr ImU32 INK = rgb(0xebe8f1);

// The shapes (docs/editor-identity.html, section 5), 16 rows each; missing rows are empty.
#define ROWS(...) {__VA_ARGS__}
const char *const NODE[16] = ROWS("", "", ".....aaaaaa", "....a......a", "...a........a", "..a..........a", "..a..........a",
                                  "..a....bb....a", "..a....bb....a", "..a..........a", "..a..........a", "...a........a",
                                  "....a......a", ".....aaaaaa");
const char *const NODE2D[16] = ROWS("", ".......aa", "......a..a", ".....a....a", "....a......a", "...a........a",
                                    "..a....bb....a", "..a....bb....a", "...a........a", "....a......a", ".....a....a",
                                    "......a..a", ".......aa");
const char *const MARKER2D[16] = ROWS("", ".......a", ".......a", ".......a", ".......a", "", "", ".aaaa..b..aaaa", "", "",
                                      ".......a", ".......a", ".......a", ".......a");
const char *const SPRITE2D[16] = ROWS("", ".aaaaaaaaaaaaaa", ".a............a", ".a.........bb.a", ".a.........bb.a",
                                      ".a............a", ".a....a.......a", ".a...aaa......a", ".a..aaaaa..a..a",
                                      ".a.aaaaaaaaaa.a", ".a.aaaaaaaaaaaa", ".aaaaaaaaaaaaaa");
const char *const ANIMATED2D[16] = ROWS("", ".aaaaaaaaaaaaaa", ".a.a.a.a.a.a.aa", ".aaaaaaaaaaaaaa", ".a............a",
                                        ".a....bb......a", ".a....bbbb....a", ".a....bbbbbb..a", ".a....bbbb....a",
                                        ".a....bb......a", ".a............a", ".aaaaaaaaaaaaaa", ".a.a.a.a.a.a.aa",
                                        ".aaaaaaaaaaaaaa");
const char *const CAMERA2D[16] = ROWS("", "", "", "..aaaaaaaaa", "..a.......a..a", "..a..bbb..a.aa", "..a.b...b.aaaa",
                                      "..a.b...b.aaaa", "..a..bbb..a.aa", "..a.......a..a", "..aaaaaaaaa");
const char *const CHARACTER[16] = ROWS("......aaaa", "......aaaa", "......aaaa", ".......aa", "....aaaaaaaa", "...a..aaaa..a",
                                       "...a..aaaa..a", "......aaaa", "......aaaa", ".....aa..aa", ".....a....a",
                                       ".....a....a", "....aa....aa", "", "bbbbbbbbbbbbbbbb");
const char *const STATIC[16] = ROWS("", ".aaaaaaaaaaaaaa", ".a.....a......a", ".a.....a......a", ".aaaaaaaaaaaaaa",
                                    ".a...a......a.a", ".a...a......a.a", ".aaaaaaaaaaaaaa", ".a.....a......a",
                                    ".a.....a......a", ".aaaaaaaaaaaaaa");
const char *const AREA[16] = ROWS("", ".aa.aa.aa.aa.aa", ".a............a", "", ".a....bbbb....a", ".a...b....b...a",
                                  ".....b....b", ".a...b....b...a", ".a....bbbb....a", "", ".a............a",
                                  ".aa.aa.aa.aa.aa");
const char *const RAYCAST[16] = ROWS("", "", "..b", "...b", "....b", ".....b", "......b", ".......b", "........b",
                                     ".........a.a", "..........aa", ".........aaa");
const char *const TILEMAP[16] = ROWS("", ".aaaaaaaaaaaaaa", ".a...a....a...a", ".a...a....a...a", ".aaaaaaaaaaaaaa",
                                     ".a...a.bb.a...a", ".a...a.bb.a...a", ".a...a....a...a", ".aaaaaaaaaaaaaa",
                                     ".a...a....a...a", ".a...a....a...a", ".aaaaaaaaaaaaaa");
const char *const LABEL[16] = ROWS("", "", "......aaaa", ".....aa..aa", "....aa....aa", "....aa....aa", "....aaaaaaaa",
                                   "....aa....aa", "....aa....aa", "....aa....aa", "", "..bbbbbbbbbbbb");
const char *const BUTTON[16] = ROWS("", "", "", "", "...aaaaaaaaaa", "..a..........a", ".a...bbbbbb...a", ".a............a",
                                    "..a..........a", "...aaaaaaaaaa", "....aaaaaaaa");
const char *const AUDIO[16] = ROWS("", "..........a", "..........aa", "..........a.a", "..........a..a", "..........a..a",
                                   "..........a", "..........a", "..........a", ".......aaaa", "......aaaaa", "......aaaa",
                                   "", ".bb.bb.bb");
const char *const INSTANCE[16] = ROWS("", ".aaaaaaaa", ".a......a", ".a......a", ".a......a", ".a....bbbbbbbb",
                                      ".a....b......b", ".aaaaab......b", "......b......b", "......b......b",
                                      "......bbbbbbbb");
const char *const CANVAS_LAYER[16] = ROWS("", "", "...aaaaaaaaaaa", "...a.........a", "...a.........a",
                                          ".bbbbbbbbbbb.a", ".b.........b.a", ".b.........baa", ".b.........b",
                                          ".b.........b", ".bbbbbbbbbbb");
// UI icons (drawn in the caller's colour).
const char *const SCRIPT[16] = ROWS("", "..aaaaaaaaa", "..a.......aa", "..a.bbbb..a.a", "..a.......aaaa", "..a.bbbbbb...a",
                                    "..a..........a", "..a.bbbbbbb..a", "..a..........a", "..a.bbbbb....a",
                                    "..a..........a", "..a..........a", "..aaaaaaaaaaaa");
const char *const EYE[16] = ROWS("", "", "", ".....aaaaaa", "...aa......aa", "..a....bb....a", ".a....bbbb....a",
                                 ".a....bbbb....a", "..a....bb....a", "...aa......aa", ".....aaaaaa");
const char *const EYE_SHUT[16] = ROWS("", "", "", "", "", "", ".a............a", "..a..........a", "...aa......aa",
                                      ".....aaaaaa", "....a..a..a..a");
const char *const OPEN_SCENE[16] = ROWS("", "..........aaaa", "...........aaa", "..........a.aa", ".aaaaaa..a...a",
                                        ".a......a", ".a.....a", ".a....a", ".a", ".a...........a", ".a...........a",
                                        ".a...........a", ".aaaaaaaaaaaaa");
const char *const ADD[16] = ROWS("", "", "", ".......aa", ".......aa", ".......aa", "....aaaaaaaa", "....aaaaaaaa",
                                 ".......aa", ".......aa", ".......aa");
#undef ROWS

PixelIcon make(const char *const rows[16], ImU32 colour)
{
    PixelIcon icon{};
    for (int i = 0; i < 16; i++)
        icon.rows[i] = rows[i] ? rows[i] : "";
    icon.colour = colour;
    return icon;
}

// Engine types by name; the rest take their base's.
const std::map<std::string, PixelIcon> &table()
{
    static const std::map<std::string, PixelIcon> icons = {
        {"Node", make(NODE, F_NODE)},
        {"Node2D", make(NODE2D, F_2D)},
        {"Marker2D", make(MARKER2D, F_2D)},
        {"Sprite2D", make(SPRITE2D, F_2D)},
        {"AnimatedSprite2D", make(ANIMATED2D, F_2D)},
        {"Background2D", make(SPRITE2D, F_2D)},
        {"Parallax2D", make(CANVAS_LAYER, F_2D)},
        {"Camera2D", make(CAMERA2D, F_2D)},
        {"TileMapLayer", make(TILEMAP, F_2D)},
        {"CollisionObject2D", make(AREA, F_BODY)},
        {"PhysicsBody2D", make(STATIC, F_BODY)},
        {"CharacterBody2D", make(CHARACTER, F_BODY)},
        {"StaticBody2D", make(STATIC, F_BODY)},
        {"Area2D", make(AREA, F_BODY)},
        {"RayCast2D", make(RAYCAST, F_BODY)},
        {"Control", make(BUTTON, F_GUI)},
        {"Button", make(BUTTON, F_GUI)},
        {"Keyboard", make(BUTTON, F_GUI)},
        {"Label", make(LABEL, F_GUI)},
        {"CanvasLayer", make(CANVAS_LAYER, F_GUI)},
        {"AudioStreamPlayer", make(AUDIO, F_AUDIO)},
    };
    return icons;
}

} // namespace

const PixelIcon &nodeIcon(const std::string &type, const TypeCatalog &catalog)
{
    static const PixelIcon instance = make(INSTANCE, F_NODE);
    if (type.rfind("instance", 0) == 0)
        return instance;
    const auto &icons = table();
    std::string t = type;
    for (int guard = 0; guard < 32 && !t.empty(); guard++)
    {
        if (auto it = icons.find(t); it != icons.end())
            return it->second;
        const CatalogType *c = catalog.find(t);
        t = c ? c->base : "";
    }
    return icons.at("Node");
}

const PixelIcon &scriptIcon()
{
    static const PixelIcon icon = make(SCRIPT, 0);
    return icon;
}
const PixelIcon &eyeIcon()
{
    static const PixelIcon icon = make(EYE, 0);
    return icon;
}
const PixelIcon &eyeShutIcon()
{
    static const PixelIcon icon = make(EYE_SHUT, 0);
    return icon;
}
const PixelIcon &openSceneIcon()
{
    static const PixelIcon icon = make(OPEN_SCENE, 0);
    return icon;
}

const PixelIcon &addIcon()
{
    static const PixelIcon icon = make(ADD, 0);
    return icon;
}

float iconPixel() { return std::max(1.0f, std::round(ImGui::GetStyle().FontScaleDpi)); }

void drawPixelIcon(ImDrawList *draw, ImVec2 at, const PixelIcon &icon, ImU32 colour, float alpha)
{
    const float p = iconPixel();
    at = {std::round(at.x), std::round(at.y)};
    const ImU32 a = colour ? colour : icon.colour;
    const ImU32 b = (INK & 0x00FFFFFFu) | (IM_COL32(0, 0, 0, 140) & 0xFF000000u);
    auto dim = [&](ImU32 c) {
        const unsigned al = unsigned(((c >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
        return (c & ~IM_COL32_A_MASK) | (al << IM_COL32_A_SHIFT);
    };
    const ImU32 ca = dim(a), cb = dim(b);
    for (int y = 0; y < 16; y++)
    {
        const char *row = icon.rows[y];
        const int n = int(std::strlen(row));
        // Runs of one tone as one rectangle.
        for (int x = 0; x < n && x < 16;)
        {
            const char c = row[x];
            int end = x + 1;
            while (end < n && end < 16 && row[end] == c)
                end++;
            if (c == 'a' || c == 'b')
                draw->AddRectFilled({at.x + x * p, at.y + y * p}, {at.x + end * p, at.y + (y + 1) * p}, c == 'a' ? ca : cb);
            x = end;
        }
    }
}
