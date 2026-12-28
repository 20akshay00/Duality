// PropertyEditor: one property's field in the inspector, by its type (docs/editor-plan.md,
// section 5.5), shaped by its doc's hints (a range: a slider; layer flags: named
// checkboxes; multiline: a text box).
//
//   int, fx12, angle   a number to drag (a slider with @range); angles in degrees
//   bool               a checkbox             Vector2   x and y to drag
//   enum               a list of its values   Color     a colour picker, rounded to the DS's 5 bits
//   String             a text field           Texture, Font, Sound, Scene, TileMap: a list of names
//   NodePath           the scene's nodes, as paths from this one ("../gun")
//   anything else      its JSON (PointList: [[x, y], ...])
//
// draw() returns a value to write when there is one: at once for a click (a checkbox,
// a list), at the end for a drag or typing (one undo step, not one per frame). A null
// value means "remove it" (back to the inherited value or the default). Values are
// written as a scene file says them, as engine values (positions in fx12, colours in
// 15 bits), so what the editor saves is what the DS loads.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "duality/core/color.h"
#include "editor/project/node_types/type_catalog.h"

#include "imgui.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

// The names a property may take, by kind.
struct InspectorChoices
{
    std::vector<std::string> textures, fonts, sounds, scenes, tileMaps, meshes, materials, collisionMeshes;
    std::vector<std::string> layerNames; // the project's collision layers (bit 1 first)
    std::vector<std::string> meshLayerNames; // its mesh layers (@flags meshLayers)
    std::vector<std::string> screenLayers; // the scene's screen plan's Image and Bitmap layers (@screenLayer)
    std::vector<std::string> animations;   // the selected AnimationPlayer's model's animations (@animation)
    std::vector<std::string> bones;        // the selected node's parent Skeleton3D's bones (@bone)
    std::vector<std::string> stories;      // the game's dialogue/*.ink stories (@story)
    // strings.csv's keys, sorted, each with its text in the canvas's language: a Label's text field
    // suggests them, and shows a key's text under it.
    std::vector<std::pair<std::string, std::string>> stringKeys;
    std::vector<std::pair<std::string, std::string>> nodes; // NodePath: (shown name, path from the node)
};

// A property's name in an inspector table's current column, ending in "..." where the column is
// too narrow; hovering shows it as code names it, its type and default, its doc, then `note` (a
// line in `colour`'s family, "" for none). `font`: the name's font (null: the panel's); `bold` the
// tooltip's.
void propertyNameCell(const CatalogMember &m, ImFont *font, ImU32 colour, ImFont *bold, const std::string &note);

class PropertyEditor
{
public:
    std::optional<OrderedJson> draw(const CatalogMember &member, const OrderedJson &value, const TypeCatalog &catalog,
                                    const InspectorChoices &choices);
    // A list to pick from, by itself (a material's shading mode): `shown` are the texts of `names`.
    std::optional<OrderedJson> pick(const OrderedJson &value, const std::vector<std::string> &names,
                                    const std::vector<std::string> &shown, bool allowNone);

private:
    std::optional<OrderedJson> number(const CatalogMember &m, const OrderedJson &value, bool angle, bool integer);
    // [x, y] or [x, y, z] (axes 2 or 3); angles in degrees.
    std::optional<OrderedJson> vector(const OrderedJson &value, int axes, bool angles);
    // `keys`: a Label's text, which may be a key of strings.csv (InspectorChoices::stringKeys).
    std::optional<OrderedJson> text(const OrderedJson &value, bool multiline,
                                    const std::vector<std::pair<std::string, std::string>> *keys = nullptr);
    std::optional<OrderedJson> colour(const OrderedJson &value);
    // `names`: the layers' (bit 1 first); `tab`: where Project settings has them.
    std::optional<OrderedJson> layerFlags(const OrderedJson &value, const std::vector<std::string> &names,
                                          const char *tab);
    std::optional<OrderedJson> json(const OrderedJson &value);

    // A drag or text edit in progress: its value until the field lets go.
    std::map<ImGuiID, OrderedJson> pending_;
    std::map<ImGuiID, std::string> texts_;
    // A colour being edited, unrounded (the DS keeps 5 bits a channel): the picker's HSV
    // sliders work from this, not from the rounded colour, so they don't jump.
    struct EditedColour
    {
        float rgba[4];
        Color rounded; // what it was written as
    };
    std::map<ImGuiID, EditedColour> colours_;
    std::string filter_; // a name list's search
};
