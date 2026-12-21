#include "duality/asset_pipeline/scenes/scene_budget.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/vram_recipe_file.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/nodes/object/registry.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/three_d/texture_memory.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/particles/particle_effect.h"
#include "duality/render/3d/particles/particle_emitter.h"
#include "duality/render/3d/standard_material_3d.h"
#include "duality/render/textures/texture.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

namespace {

using json = nlohmann::ordered_json;

constexpr int MAX_POLYGONS = GX_MAX_POLYGONS, MAX_VERTICES = GX_MAX_VERTICES; // a frame
constexpr int WARN_PERCENT = 90;
constexpr int MAX_INSTANCE_DEPTH = 16;

const char *formatName(TexelFormat f)
{
    switch (f)
    {
    case TexelFormat::A3I5: return "A3I5";
    case TexelFormat::Palette4: return "Palette4";
    case TexelFormat::Palette16: return "Palette16";
    case TexelFormat::Palette256: return "Palette256";
    case TexelFormat::Compressed4x4: return "Compressed4x4";
    case TexelFormat::A5I3: return "A5I3";
    case TexelFormat::Direct: return "Direct";
    default: return "?";
    }
}

std::string kilobytes(int bytes)
{
    char text[32];
    std::snprintf(text, sizeof text, bytes % 1024 ? "%.1f KB" : "%.0f KB", bytes / 1024.0);
    return text;
}

// What the walk found, in tree order.
struct Walk
{
    const SceneBudgetBook &book;
    const SceneSource &sources;
    const BudgetedNodeOf &kindOf;
    bool spritesOn3D = true; // false: the scene shows only the sub engine's screen, or its recipe gives 3D
                             // no texture memory (Texture::uploadQuad: then sprites are drawn through OAM)
    SceneBudget &out;
    std::vector<std::string> textures; // distinct, in the order first met; "\x01rear" for a rear plane
    std::set<std::string> seen;

    void texture(const std::string &name)
    {
        // Not in the book: a texture the game's code makes, or the model costs are missing. Left out.
        if (!name.empty() && book.textures.count(name) && seen.insert(name).second)
            textures.push_back(name);
    }

    static std::string prop(const json &node, const char *key)
    {
        const auto props = node.find("props");
        if (props == node.end() || !props->is_object())
            return "";
        const auto v = props->find(key);
        return v != props->end() && v->is_string() ? v->get<std::string>() : "";
    }

    void nodes(const json &scene, int depth)
    {
        const auto list = scene.find("nodes");
        if (list == scene.end() || !list->is_array())
            return;
        for (const json &n : *list)
        {
            if (!n.is_object())
                continue;
            // An instance's own groups join its scene root's (scene_converter.cpp), counted again
            // when the root has them too: the count errs high.
            if (const auto groups = n.find("groups"); groups != n.end() && groups->is_array())
                out.groupMemberships += int(groups->size());
            if (n.contains("instance") && n["instance"].is_string())
            {
                if (depth < MAX_INSTANCE_DEPTH)
                    if (std::optional<std::string> text = sources ? sources(n["instance"]) : std::nullopt)
                    {
                        const json inner = json::parse(*text, nullptr, false, true);
                        if (!inner.is_discarded())
                            nodes(inner, depth + 1);
                    }
                continue;
            }
            node(n);
        }
    }

    void node(const json &n)
    {
        const std::string type = n.value("type", "");
        switch (kindOf(type))
        {
        case BudgetedNode::Mesh:
        {
            const auto mesh = book.meshes.find(prop(n, "mesh"));
            if (mesh == book.meshes.end())
                return;
            out.polygons += mesh->second.polygons;
            out.vertices += mesh->second.vertices;
            // MeshInstance3D::holdTextures: an override replaces every surface's material, its texture held once.
            const std::string override = prop(n, "materialOverride");
            if (!override.empty())
            {
                const auto t = book.materialTextures.find(override);
                texture(t == book.materialTextures.end() ? "" : t->second);
                return;
            }
            for (const std::string &material : mesh->second.surfaceMaterials)
            {
                const auto t = book.materialTextures.find(material);
                texture(t == book.materialTextures.end() ? "" : t->second);
            }
            return;
        }
        case BudgetedNode::Particles:
        {
            const auto effect = book.effects.find(prop(n, "effect"));
            if (effect == book.effects.end())
                return;
            out.polygons += effect->second.particles; // a quad each
            out.vertices += effect->second.particles * 4;
            texture(effect->second.texture);
            return;
        }
        case BudgetedNode::Sprite:
        {
            // Sprite2D::acquireTexture: a sprite on the main engine's screen also holds its quad form, when the
            // recipe gives 3D texture memory (spritesOn3D).
            const std::string screens = prop(n, "screens");
            if (!spritesOn3D || screens == "Bottom")
                return;
            const std::string name = prop(n, "texture");
            if (book.textures.count(name))
            {
                out.polygons += 1;
                out.vertices += 4;
                texture(name);
            }
            return;
        }
        case BudgetedNode::Sprite3D:
        {
            // Sprite3D::acquireTexture: one quad, its texture's quad form held whatever the screen.
            const std::string name = prop(n, "texture");
            if (book.textures.count(name))
            {
                out.polygons += 1;
                out.vertices += 4;
                texture(name);
            }
            return;
        }
        case BudgetedNode::RearPlane:
            if (seen.insert("\x01rear").second)
                textures.push_back("\x01rear");
            return;
        case BudgetedNode::Other: return;
        }
    }
};

// The bytes of [offset, offset + bytes) that fall in each slot.
void addToSlots(int offset, int bytes, int slotBytes[4])
{
    for (int s = 0; s < TEXTURE_SLOT_COUNT; s++)
    {
        const int lo = std::max(offset, s * TEXTURE_SLOT_BYTES), hi = std::min(offset + bytes, (s + 1) * TEXTURE_SLOT_BYTES);
        if (hi > lo)
            slotBytes[s] += hi - lo;
    }
}

std::string slotList(uint8_t mask)
{
    std::string out;
    for (int s = 0; s < TEXTURE_SLOT_COUNT; s++)
        if ((mask >> s) & 1)
            out += (out.empty() ? "" : ", ") + std::to_string(s);
    return out.empty() ? "none" : out;
}

} // namespace

SceneBudgetBook makeSceneBudgetBook(const std::vector<BakedArt> &art, const AssetCosts &modelCosts,
                                    const std::vector<ConvertedModel> &models,
                                    const std::vector<ConvertedMaterial> &materials,
                                    const std::vector<ConvertedEffect> &effects)
{
    SceneBudgetBook book;
    book.textures = modelCosts.textures;
    book.meshes = modelCosts.meshes;
    auto addTexture = [&](const BakedArt &a) {
        TextureUploadSize size;
        if (a.texture3D) // its stored 3D form (textures_3d::upload)
        {
            const BakedTexture3D &t = *a.texture3D;
            size = {t.format, t.width, t.height, std::max(1, t.frameCount), int(t.palette.size())};
        }
        else if (a.has2D && !a.background && !a.bitmap) // a sprite's tiles as quads (uploadSpriteTiles)
        {
            const bool bpp4 = a.format == SpriteFormat::Bpp4;
            size = {bpp4 ? TexelFormat::Palette16 : TexelFormat::Palette256, a.width, a.height,
                    std::max(1, a.frameCount), bpp4 ? 16 : int(a.palette.size()) + 1};
        }
        else
            return; // a background: never a 3D texture
        book.textures[a.name] = size;
    };
    for (const BakedArt &a : art)
        addTexture(a);
    for (const ConvertedMaterial &m : mergeMaterials(materials, models))
        book.materialTextures[m.name] = m.albedoTexture;
    for (const ConvertedEffect &e : effects)
    {
        SceneBudgetBook::EffectCost &cost = book.effects[e.name];
        cost.texture = e.texture;
        for (const ParticleLayerData &layer : e.layers)
            cost.particles += ParticleEmitter::capacityWanted(layer);
    }
    return book;
}

SceneBudgetBook loadSceneBudgetBook(const std::string &artRoot, const AssetCosts &modelCosts,
                                    const std::vector<ConvertedModel> &models, const std::string &materialRoot,
                                    const std::string &effectRoot)
{
    std::vector<std::string> ignored, ignoredWarnings;
    std::vector<BakedArt> art;
    if (!artRoot.empty())
        for (const std::string &file : findArtFiles(artRoot))
            if (BakedArt a; convertArtFile(artRoot, file, a, ignored, ignoredWarnings))
                art.push_back(std::move(a));
    std::vector<ConvertedMaterial> materials;
    if (!materialRoot.empty())
        for (const std::string &file : findMaterialFiles(materialRoot))
            if (ConvertedMaterial m; convertMaterialFile(materialRoot, file, {}, m, ignored))
                materials.push_back(std::move(m));
    std::vector<ConvertedEffect> effects;
    if (!effectRoot.empty())
        for (const std::string &file : findEffectFiles(effectRoot))
        {
            std::string text;
            ConvertedEffect e;
            e.name = effectName(effectRoot, file);
            if (readTextFile(file, text) && parseEffect(file, text, {}, e, ignored))
                effects.push_back(std::move(e));
        }
    return makeSceneBudgetBook(art, modelCosts, models, materials, effects);
}

SceneBudgetBook registeredSceneBudgetBook()
{
    SceneBudgetBook book;
    for (const Texture *t = Texture::first(); t; t = t->next())
    {
        if (const Texture3DData *d = t->texture3D())
            book.textures[t->name()] = {d->format, d->width, d->height, std::max(1, t->frameCount()), d->paletteColours};
        else if (t->hasOamForm())
        {
            const bool bpp4 = t->format() == SpriteFormat::Bpp4;
            book.textures[t->name()] = {bpp4 ? TexelFormat::Palette16 : TexelFormat::Palette256, t->width(), t->height(),
                                        std::max(1, t->frameCount()),
                                        !t->data() ? 0 : bpp4 ? 16 : t->data()->colourCount + 1};
        }
    }
    auto materialName = [](const StandardMaterial3D *m) -> std::string {
        const char *name = m ? StandardMaterial3D::nameOf(m) : nullptr;
        return name ? name : "";
    };
    for (const MaterialEntry *e = MaterialEntry::first(); e; e = e->next())
    {
        const Texture *albedo = e->material().albedoTexture;
        book.materialTextures[e->name()] = albedo ? albedo->name() : "";
    }
    for (const MeshEntry *e = MeshEntry::first(); e; e = e->next())
    {
        const Mesh &mesh = e->mesh();
        MeshCost &cost = book.meshes[mesh.name];
        cost.polygons = mesh.polygons;
        cost.vertices = mesh.vertices;
        for (int i = 0; i < mesh.surfaceCount; i++)
            cost.surfaceMaterials.push_back(
                mesh.surfaces[i].materialId ? materialName(StandardMaterial3D::find(mesh.surfaces[i].materialId)) : "");
    }
    for (const ParticleEffect *e = ParticleEffect::first(); e; e = e->next())
    {
        SceneBudgetBook::EffectCost &cost = book.effects[e->name()];
        const Texture *t = e->texture();
        cost.texture = t ? t->name() : "";
        for (int i = 0; i < e->layerCount(); i++)
            cost.particles += ParticleEmitter::capacityWanted(e->layer(i));
    }
    return book;
}

BudgetedNode registeredBudgetedNode(const std::string &type)
{
    const TypeInfo *t = registry::find(type.c_str());
    if (!t)
        return BudgetedNode::Other;
    static const std::pair<const char *, BudgetedNode> KINDS[] = {{"MeshInstance3D", BudgetedNode::Mesh},
                                                                   {"Particles3D", BudgetedNode::Particles},
                                                                   {"Sprite2D", BudgetedNode::Sprite},
                                                                   {"Sprite3D", BudgetedNode::Sprite3D},
                                                                   {"RearPlane3D", BudgetedNode::RearPlane}};
    for (const auto &[name, kind] : KINDS)
        if (const TypeInfo *k = registry::find(name); k && t->inherits(*k))
            return kind;
    return BudgetedNode::Other;
}

SceneBudget sceneBudget(const std::string &sceneJson, const SceneSource &sources, const SceneBudgetBook &book,
                        const VramRecipe &projectRecipe, const BudgetedNodeOf &kindOf)
{
    SceneBudget out;
    const json scene = json::parse(sceneJson, nullptr, false, true);
    if (scene.is_discarded() || !scene.is_object())
        return out; // the scene converter reports it

    VramRecipe recipe = projectRecipe;
    if (scene.contains("vramRecipe"))
    {
        std::string problem;
        if (!parseVramRecipe(scene["vramRecipe"], recipe, problem))
            return out; // likewise
    }
    const VramAssignment vram = assignVram(recipe);
    Walk walk{book, sources, kindOf, true, out, {}, {}};
    // A Single scene on the bottom screen is the sub engine's by default, and a recipe without 3D texture
    // memory draws every sprite through OAM: either way its sprites take no 3D memory.
    walk.spritesOn3D = !(scene.value("layout", "") == "Single" && scene.value("screen", "") == "Bottom") &&
                       vram.textureSlots != 0;
    walk.nodes(scene, 0);
    if (out.polygons * 100 > MAX_POLYGONS * WARN_PERCENT || out.vertices * 100 > MAX_VERTICES * WARN_PERCENT)
    {
        char text[256];
        std::snprintf(text, sizeof text,
                      "up to %d polygons and %d vertices a frame, near or past the DS's %d and %d: past them, the "
                      "rest of the frame isn't drawn. Culling may keep it under; check the resource monitor (F4)",
                      out.polygons, out.vertices, MAX_POLYGONS, MAX_VERTICES);
        out.warnings.push_back(text);
    }
    // GroupMemberships holds every node's groups in the tree at once; nodes spawned at run time add theirs.
    if (out.groupMemberships * 100 > DL_GROUP_MEMBERSHIPS * WARN_PERCENT)
    {
        char text[256];
        std::snprintf(text, sizeof text,
                      "%d group memberships, near or past the %d the engine holds (Project Settings > Engine limits > "
                      "Group memberships); nodes added at run time add theirs, and past it the game panics",
                      out.groupMemberships, DL_GROUP_MEMBERSHIPS);
        out.warnings.push_back(text);
    }

    out.slotMask = vram.textureSlots;
    out.paletteBytesMapped = vram.texturePaletteBytes;
    if (walk.textures.empty())
        return out;

    TextureMemory memory;
    memory.reset(vram.textureSlots, vram.texturePaletteBytes);
    const std::string recipeText = "the \"" + vramRecipeLabel(recipe) + "\" VRAM recipe";
    auto whereThingsWent = [&] {
        std::string text;
        for (const PlacedTexture &p : out.placed)
        {
            text += "\n    " + p.name + ": " + kilobytes(p.texelBytes) + " in slot " + std::to_string(p.texelSlot);
            if (p.indexBytes)
                text += " + " + kilobytes(p.indexBytes) + " of block indices in slot 1";
        }
        return text;
    };
    for (const std::string &name : walk.textures)
    {
        if (name == "\x01rear")
        {
            // RearPlane3D's bitmap takes slots 2 and 3 whole (textures_3d::uploadRearPlane).
            PlacedTexture p{"rear plane", 2, 2 * TEXTURE_SLOT_BYTES, 0, 0};
            const TextureAllocation a2 = memory.allocateSlot(2), a3 = memory.allocateSlot(3);
            if (!a2.valid() || !a3.valid())
            {
                out.errors.push_back("RearPlane3D needs texture slots 2 and 3 whole, and " + recipeText +
                                     " maps slots " + slotList(out.slotMask) + (out.placed.empty() ? "" : "; taken:") +
                                     whereThingsWent());
                return out;
            }
            addToSlots(a2.texelOffset, 2 * TEXTURE_SLOT_BYTES, out.slotBytes);
            out.placed.push_back(p);
            continue;
        }
        const TextureUploadSize &t = book.textures.at(name);
        const char *format = formatName(t.format);
        char size[96];
        std::snprintf(size, sizeof size, "%dx%d %s%s", t.width, t.height, format,
                      t.frames > 1 ? (", " + std::to_string(t.frames) + " frames").c_str() : "");
        if (out.slotMask == 0)
        {
            out.errors.push_back("texture '" + name + "' (" + size + ") is drawn in 3D, and " + recipeText +
                                 " gives 3D no texture memory (use \"3D\" or larger)");
            return out;
        }
        const TextureAllocation a = memory.allocateTexels(t.format, t.width, t.height, t.frames);
        PlacedTexture p{name, -1, texelBytes(t.width, t.height, t.format) * t.frames,
                        t.format == TexelFormat::Compressed4x4 ? blockIndexBytes(t.width, t.height, t.format) * t.frames
                                                               : 0,
                        0};
        if (!a.valid())
        {
            std::string why = t.format == TexelFormat::Compressed4x4 && !memory.canHoldCompressed4x4()
                                  ? " (Compressed4x4 needs slot 1 and slot 0 or 2: \"3DBigTextures\" or \"3DAllVram\")"
                                  : "";
            out.errors.push_back("3D texture memory full: texture '" + name + "' (" + size + ", " +
                                 kilobytes(p.texelBytes) + ") doesn't fit; " + recipeText + " maps slots " +
                                 slotList(out.slotMask) + why + ". Taken, in tree order:" + whereThingsWent());
            return out;
        }
        p.texelSlot = a.texelOffset / TEXTURE_SLOT_BYTES;
        addToSlots(a.texelOffset, p.texelBytes, out.slotBytes);
        if (a.blockIndexOffset >= 0)
            addToSlots(a.blockIndexOffset, p.indexBytes, out.slotBytes);
        if (t.paletteColours > 0)
        {
            const int32_t at = memory.allocatePalette(t.format, t.paletteColours);
            if (at < 0)
            {
                out.errors.push_back("3D texture palette memory full: texture '" + name + "' needs " +
                                     std::to_string(t.paletteColours) + " colours, and " + recipeText + " gives " +
                                     kilobytes(out.paletteBytesMapped) + ", " +
                                     kilobytes(memory.paletteBytesTaken()) + " of it taken");
                return out;
            }
            p.paletteBytes = t.paletteColours * 2;
        }
        out.placed.push_back(p);
    }
    out.paletteBytes = memory.paletteBytesTaken();
    return out;
}

std::string sceneBudgetLine(const std::string &where, const SceneBudget &b)
{
    char text[256];
    std::snprintf(text, sizeof text, "%s: at most %d polygons (%d %%) and %d vertices (%d %%) a frame, fewer when culled",
                  where.c_str(), b.polygons, b.polygons * 100 / MAX_POLYGONS, b.vertices, b.vertices * 100 / MAX_VERTICES);
    std::string line = text;
    if (!b.placed.empty())
    {
        line += "; 3D textures";
        for (int s = 0; s < TEXTURE_SLOT_COUNT; s++)
            if ((b.slotMask >> s) & 1)
                line += " slot " + std::to_string(s) + " " + kilobytes(b.slotBytes[s]) + "/128 KB,";
        line += " palettes " + kilobytes(b.paletteBytes) + "/" + kilobytes(b.paletteBytesMapped);
    }
    return line;
}
