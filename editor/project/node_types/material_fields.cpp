#include "editor/project/node_types/material_fields.h"

namespace {

using Json = nlohmann::ordered_json;

MaterialField field(const char *group, const char *name, const char *type, Json defaultValue, const char *summary)
{
    MaterialField f;
    f.member.group = group;
    f.member.name = name;
    f.member.type = type;
    f.member.defaultValue = std::move(defaultValue);
    f.member.summary = summary;
    return f;
}

MaterialField choice(const char *group, const char *name, const char *enumName, std::vector<std::string> values,
                     const char *summary)
{
    MaterialField f = field(group, name, "enum", values.front(), summary);
    f.member.enumName = enumName;
    f.values = std::move(values);
    return f;
}

std::vector<MaterialField> makeFields()
{
    std::vector<MaterialField> fields = {
        field("Albedo", "albedoColor", "Color", "#ffffff",
              "The surface's colour, multiplied with its texture. Alpha below 255 makes it see-through, in 31 steps."),
        field("Albedo", "albedoTexture", "Texture", nullptr, "An image from art/ on the surface, by the mesh's texture coordinates."),
        field("Albedo", "albedoViewport", "String", nullptr,
              "A SubViewport's name: its picture is shown on the surface in place of the texture."),
        choice("Light", "shadingMode", "ShadingMode", {"Unshaded", "Lambert", "Toon", "Highlight"},
               "How light shades it. Unshaded: its colour as it is. Lambert: lit by the scene's lights. Toon: the light "
               "level picks one of the environment's toon colours. Highlight: lit, plus the environment's highlight "
               "colour where the light is strongest. A screen shows Toon or Highlight, not both."),
        field("Light", "specular", "Color", "#000000", "The colour of its shine where it reflects a light. Black: none."),
        field("Light", "emission", "Color", "#000000", "A colour added whatever the light, for things that glow."),
        field("Light", "fog", "bool", true, "Whether the environment's fog covers it."),
        field("Texture coordinates", "uv1Scale", "Vector2", Json::array({1, 1}),
              "How many times the texture repeats across the mesh's 0 to 1 coordinates."),
        field("Texture coordinates", "uv1Offset", "Vector2", Json::array({0, 0}),
              "Moves the texture on the surface. 1 is the whole texture."),
        field("Texture coordinates", "textureRepeat", "bool", true,
              "Past its edge the texture starts again. Off: its last pixels are stretched."),
        choice("Drawing", "cullMode", "CullMode", {"Back", "Front", "Disabled"},
               "Which side of its faces is hidden. Back: only the front is drawn, the usual. Front: only the inside. "
               "Disabled: both sides are drawn."),
        field("Drawing", "wireframe", "bool", false, "Only the edges of its polygons are drawn."),
        field("Drawing", "depthTestEqual", "bool", false,
              "Drawn only where something is already at the same depth: a decal on a surface."),
        field("Drawing", "depthDrawTranslucent", "bool", false,
              "See-through pixels hide what is drawn behind them later."),
        field("Outline and shadow", "outlineColor", "Color", "#00000000",
              "The outline's colour where the environment draws outlines. Alpha 0: the environment's edge colour."),
        field("Outline and shadow", "polygonId", "int", 0,
              "A number from 0 to 63. Outlines are drawn between different numbers, and see-through surfaces with the "
              "same number don't show through each other."),
        field("Outline and shadow", "shadowVolume", "bool", false,
              "The mesh isn't drawn: it darkens the solid surfaces inside it, in the albedo colour. Needs a closed mesh "
              "and an alpha below 255."),
    };
    for (MaterialField &f : fields)
    {
        if (f.member.name == "shadingMode")
            f.member.defaultValue = "Lambert";
        if (f.member.name == "polygonId")
        {
            f.member.hasRange = true;
            f.member.rangeMax = 63;
        }
    }
    return fields;
}

} // namespace

const std::vector<MaterialField> &materialFields()
{
    static const std::vector<MaterialField> FIELDS = makeFields();
    return FIELDS;
}
