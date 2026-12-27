#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per mesh: camera-relative matrices, 64-bit products

#include "duality/nodes/servers/renderer_3d.h"

#include "duality/core/color.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/directional_light3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/rear_plane3d.h"
#include "duality/nodes/3d/shadow_volume3d.h"
#include "duality/nodes/3d/skeleton/skeleton3d.h"
#include "duality/nodes/3d/sky3d.h"
#include "duality/nodes/3d/sprites/sprite3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/platform.h"
#include "duality/platform/three_d/texel_format.h"
#include "duality/render/3d/fog_table.h"
#include "duality/render/3d/particles/particle_quads.h"
#include "duality/render/3d/world_sprite_quads.h"
#include "duality/render/textures/texture.h"
#include "duality/render/textures/textures_3d.h"

#include <cstring>

namespace renderer_3d {

namespace {

constexpr uint16_t WHITE = rgb15(31, 31, 31);

int clamp31(int v) { return v < 0 ? 0 : v > 31 ? 31 : v; }

// a + b x c per channel (5 bits each, c as a level 0..31), saturated.
uint16_t addProduct(uint16_t a, uint16_t b, uint16_t c)
{
    auto ch = [](uint16_t v, int i) { return int((v >> (5 * i)) & 31); };
    int out[3];
    for (int i = 0; i < 3; i++)
        out[i] = clamp31(ch(a, i) + (ch(b, i) * ch(c, i) + 15) / 31);
    return rgb15(out[0], out[1], out[2]);
}

int alpha5(const Color &c) { return (c.alpha * 31 + 127) / 255; }

// A level 0..1 (fx12) as a toon table index 0..31.
int levelIndex(fx12 level)
{
    const int32_t raw = level.raw() < 0 ? 0 : level.raw() > 4096 ? 4096 : level.raw();
    return int((raw * 31 + 2048) >> 12);
}

// What one walk of the tree finds before anything is drawn.
struct Scene3D
{
    const ScreenEnvironment *environment = nullptr;
    const DirectionalLight3D *lights[DirectionalLight3D::MAX_LIGHTS] = {};
    int lightCount = 0;
    bool toon = false, highlight = false; // a visible mesh uses them
    const RearPlane3D *rearPlane = nullptr; // the last in tree order
    const Sky3D *sky = nullptr;             // the last visible one in tree order
};

// TypeInfo::drawnKinds3D's bits. A type can have several.
namespace kind3D {
enum : uint16_t
{
    KNOWN = 1 << 0, // the others are worked out
    NODE_3D = 1 << 1,
    ENVIRONMENT = 1 << 2,
    REAR_PLANE = 1 << 3,
    SKY = 1 << 4,
    LIGHT = 1 << 5,
    MESH = 1 << 6,
    PARTICLES = 1 << 7,
    SPRITE = 1 << 8,
    SHADOW_VOLUME = 1 << 9,
};

template <class T> uint16_t bitIf(const TypeInfo &type, int bit) { return uint16_t(Node::typeIs<T>(type) ? bit : 0); }

uint16_t of(const Node &node)
{
    const TypeInfo &type = node.type();
    if (type.drawnKinds3D == 0)
        type.drawnKinds3D = uint16_t(
            KNOWN | bitIf<Node3D>(type, NODE_3D) | bitIf<ScreenEnvironment>(type, ENVIRONMENT) |
            bitIf<RearPlane3D>(type, REAR_PLANE) | bitIf<Sky3D>(type, SKY) | bitIf<DirectionalLight3D>(type, LIGHT) |
            bitIf<MeshInstance3D>(type, MESH) | bitIf<Particles3D>(type, PARTICLES) | bitIf<Sprite3D>(type, SPRITE) |
            bitIf<ShadowVolume3D>(type, SHADOW_VOLUME));
    return type.drawnKinds3D;
}

// node as a T if `kinds` has the bit for it.
template <class T> const T *as(const Node &node, uint16_t kinds, int bit)
{
    return kinds & bit ? static_cast<const T *>(&node) : nullptr;
}
} // namespace kind3D

void survey(const Node &node, Scene3D &scene)
{
    const uint16_t kinds = kind3D::of(node);
    if (const ScreenEnvironment *env = kind3D::as<ScreenEnvironment>(node, kinds, kind3D::ENVIRONMENT);
        env && env->appliesTo(Engine::Main))
        scene.environment = env; // the last in tree order wins, as for the 2D effects
    if (const RearPlane3D *plane = kind3D::as<RearPlane3D>(node, kinds, kind3D::REAR_PLANE))
        scene.rearPlane = plane;
    if (const Node3D *n3 = kind3D::as<Node3D>(node, kinds, kind3D::NODE_3D); n3 && !n3->isVisibleInTree())
        return; // hidden: its subtree too
    if (const Sky3D *sky = kind3D::as<Sky3D>(node, kinds, kind3D::SKY))
        scene.sky = sky;
    if (const DirectionalLight3D *light = kind3D::as<DirectionalLight3D>(node, kinds, kind3D::LIGHT))
        if (scene.lightCount < DirectionalLight3D::MAX_LIGHTS)
            scene.lights[scene.lightCount++] = light;
    if (const MeshInstance3D *mesh = kind3D::as<MeshInstance3D>(node, kinds, kind3D::MESH); mesh && mesh->mesh)
        for (int i = 0; i < mesh->mesh->surfaceCount; i++)
        {
            const ShadingMode mode = mesh->material(i).shadingMode;
            scene.toon = scene.toon || mode == ShadingMode::Toon;
            scene.highlight = scene.highlight || mode == ShadingMode::Highlight;
        }
    for (const Node &child : node.children())
        survey(child, scene);
}

AlbedoTexture albedoOf(const Texture *texture)
{
    AlbedoTexture a;
    if (!texture || !texture->quadReady())
        return a;
    a.ready = true;
    a.imageParameter = texture->quadImage(0);
    a.paletteParameter = texture->quadPalette();
    if (const Texture3DData *stored = texture->texture3D())
    {
        a.width = stored->artWidth;
        a.height = stored->artHeight;
    }
    else
    {
        a.width = texture->width();
        a.height = texture->height();
    }
    return a;
}

// The frame's outline colours (materials' outlineColor): each takes a group of 8 polygon IDs, so one
// EDGE_COLOR entry, from group 7 down; a material without one keeps its polygonId's group, in the
// environment's edgeColor. Filled during the walk; build() writes the colours after it, since EDGE_COLOR
// applies to the whole list.
struct OutlineGroups
{
    uint16_t colours[8] = {};
    uint8_t taken = 0;      // groups given to an outline colour (bit n: group n)
    uint8_t plain = 0;      // groups that materials without one use
    int count = 0;          // outline colours given a group: group 7 - count is next
    int leftOut = 0;        // outline colours past 8, drawn in the last group's colour

    // The polygon ID a material's polygons carry.
    uint8_t idFor(const StandardMaterial3D &m)
    {
        if (m.outlineColor.alpha == 0)
        {
            plain = uint8_t(plain | 1u << (m.polygonId >> 3 & 7));
            return uint8_t(m.polygonId & 63);
        }
        const uint16_t colour = uint16_t(m.outlineColor.value & 0x7FFF);
        int group = -1;
        for (int i = 0; i < count && group < 0; i++)
            if (colours[7 - i] == colour)
                group = 7 - i;
        if (group < 0 && count < 8)
        {
            group = 7 - count++;
            colours[group] = colour;
            taken = uint8_t(taken | 1u << group);
        }
        else if (group < 0)
        {
            leftOut++;
            group = 0;
        }
        return uint8_t(group << 3 | (m.polygonId & 7));
    }
};

struct Walk
{
    const CameraView &view;
    const Scene3D &scene;
    ShadeTable table;
    uint16_t ambient;
    GeometryList &list;
    CallOwners owners;
    const ViewportTextures *viewports;
    bool culling;     // prepareCulling worked: box-test each mesh
    Vector3 viewPoint; // meshInView's point
    struct Later *later; // translucent meshes, drawn after the walk
    OutlineGroups *outlines;
    BillboardAxes upright; // Sprite3D::uprightAxes for this camera
};

// A translucent mesh kept for the end of the frame. Its matrix is worked out again then (few bytes on the
// stack, which is in the DS's small DTCM).
struct DeferredMesh
{
    const MeshInstance3D *instance; // or:
    const ShadowVolume3D *volume;
    const Skeleton3D *skeleton;
    const Particles3D *particles; // or a Particles3D's layers
    fx12 depth;  // its origin's z in the camera's view (more negative: farther)
    bool shadow; // a shadow volume (or a mesh with a shadowVolume material): drawn before the see-through meshes
    const Sprite3D *sprite = nullptr; // or a see-through Sprite3D (depth: its pivot's)
};
struct Later
{
    DeferredMesh meshes[MAX_SORTED_TRANSLUCENT];
    int count = 0;
    int culled = 0;
    ParticleQuadCounts particles; // all Particles3D's drawn this frame
    // Opaque Sprite3Ds, drawn together after the walk so that a run of one look shares a BEGIN.
    const Sprite3D *opaqueSprites[MAX_OPAQUE_SPRITES];
    int opaqueSpriteCount = 0;
    SpriteQuadCounts sprites; // all Sprite3Ds drawn this frame
};

// The picture of the SubViewport a material names; not ready without one of that name.
AlbedoTexture albedoOfViewport(const char *name, const ViewportTextures *viewports)
{
    if (viewports && viewports->textureSlot >= 0)
        for (int i = 0; i < viewports->count; i++)
            if (std::strcmp(viewports->viewports[i]->name(), name) == 0)
                return viewportTexture(viewports->textureSlot, i);
    return {};
}

void collect(Node &node, ViewportTextures &out)
{
    if (SubViewport *v = node.as<SubViewport>(); v && out.count < VIEWPORT_COUNT)
        out.viewports[out.count++] = v;
    for (Node &child : node.children())
        collect(child, out);
}

// One surface of a mesh: its material's state, the mesh's matrix before the first, then the call.
void addSurface(const Node &owner, const MeshSurface &surface, const StandardMaterial3D &material, uint8_t lights,
                const MeshMatrix &matrix, bool &matrixSent, const Walk &walk)
{
    AlbedoTexture solid;
    const bool tableMode = material.shadingMode == ShadingMode::Toon || material.shadingMode == ShadingMode::Highlight;
    const AlbedoTexture albedo = material.albedoViewport ? albedoOfViewport(material.albedoViewport, walk.viewports)
                                                         : albedoOf(material.albedoTexture);
    if (tableMode && !material.albedoTexture && !material.albedoViewport)
        solid.ready = textures_3d::solidColour(material.albedoColor.value, solid.imageParameter,
                                               solid.paletteParameter);
    MeshLook look = meshLook(material, lights, walk.table, walk.ambient, albedo, solid);
    if (!look.drawn)
        return;
    const uint8_t id = walk.outlines->idFor(material);
    look.attributes.id = uint8_t(material.shadowVolume && id == 0 ? 1 : id); // a shadow with ID 0 would be a mask
    GeometryList &list = walk.list;
    auto send = [&](const GxPolygonAttributes &attributes) {
        list.polygonAttributes(attributes); // takes effect at the surface's first BEGIN_VTXS
        list.diffuseAmbient(look.diffuse, look.ambient, look.diffuseAsColor);
        list.specularEmission(look.specular, look.emission);
        if (look.textured)
        {
            list.textureImage(look.imageParameter);
            list.paletteBase(look.paletteParameter);
            list.matrixMode(GxMatrixMode::Texture);
            list.matrixLoad(look.textureMatrix);
            list.matrixMode(GxMatrixMode::PositionVector);
        }
        else
            list.textureImage(0);
        if (!matrixSent) // once per mesh: the texture matrix loads leave the position matrix alone
        {
            list.matrixLoad(matrix.loaded.toGx());
            list.matrixScale(matrix.scale);
            matrixSent = true;
        }
        const int call = list.callCount();
        if (call < walk.owners.capacity)
            walk.owners.nodes[call] = &owner;
        list.callPacked(surface.words, surface.wordCount, surface.polygons, surface.vertices); // from the ROM data
    };
    if (material.shadowVolume)
    {
        // A shadow volume is sent twice (GBATEK "DS 3D Shadow Polygons"): first its back faces as the mask,
        // ID 0, which marks the pixels where a solid surface is in front of them (inside or beyond the
        // volume); then (look.attributes) its front faces as the shadow, drawn on the marked pixels they are
        // in front of, so where a surface lies inside the volume. The two must stay in this order, together.
        GxPolygonAttributes mask = look.attributes;
        mask.id = 0;
        mask.front = false;
        mask.back = true;
        send(mask);
    }
    send(look.attributes);
}

// A skinned mesh's skeleton: its parent, if that's a Skeleton3D with the mesh's bones (else it isn't
// drawn: its stack slots would hold nothing meaningful).
const Skeleton3D *skeletonFor(const MeshInstance3D &instance, const Mesh &mesh)
{
    const Skeleton3D *skeleton = instance.parent() ? instance.parent()->as<Skeleton3D>() : nullptr;
    const SkeletonData *data = skeleton ? skeleton->data() : nullptr;
    return data && data->boneCount == mesh.boneCount && data->scaleShift == mesh.scaleShift ? skeleton : nullptr;
}

// The bones' matrices into their stack slots (bone_pose.h): the mesh's matrix kept in the slot below
// the first bone's, then for each bone that matrix times the bone's pose. The surfaces' own commands
// restore the slots. The current matrix is left as the last bone's.
void addBoneMatrices(const Skeleton3D &skeleton, const MeshMatrix &matrix, GeometryList &list)
{
    const SkeletonData &data = *skeleton.data();
    const int first = data.firstSlot();
    list.matrixLoad(matrix.loaded.toGx());
    list.matrixScale(matrix.scale);
    list.matrixStore(first - 1);
    for (int bone = 0; bone < data.boneCount; bone++)
    {
        if (bone > 0)
            list.matrixRestore(first - 1);
        list.matrixMultiply(skeleton.bonePose(bone).gxMatrix());
        list.matrixStore(first + bone);
    }
}

// Whether a material shows the scene behind it: alpha 1..30 on the DS, or a texture with per-texel alpha.
bool translucentMaterial(const StandardMaterial3D &m)
{
    const int alpha = alpha5(m.albedoColor);
    if (alpha > 0 && alpha < 31)
        return true;
    if (!m.albedoTexture)
        return false;
    const AlbedoTexture a = albedoOf(m.albedoTexture);
    const uint32_t format = a.imageParameter >> 26 & 7;
    return a.ready && (format == uint32_t(TexelFormat::A3I5) || format == uint32_t(TexelFormat::A5I3));
}

void drawInstance(const MeshInstance3D &instance, const Skeleton3D *skeleton, const MeshMatrix &matrix,
                  const Walk &walk)
{
    const Mesh &mesh = *instance.mesh;
    uint8_t lights = 0;
    for (int i = 0; i < walk.scene.lightCount; i++)
        if (walk.scene.lights[i]->lightCullMask & instance.layers)
            lights = uint8_t(lights | 1u << i);
    bool matrixSent = false;
    if (skeleton)
    {
        addBoneMatrices(*skeleton, matrix, walk.list);
        matrixSent = true; // the surfaces restore their bones' slots
    }
    for (int s = 0; s < mesh.surfaceCount; s++)
        addSurface(instance, mesh.surfaces[s], instance.material(s), lights, matrix, matrixSent, walk);
}

void drawVolume(const ShadowVolume3D &volume, const MeshMatrix &matrix, const Walk &walk)
{
    const Mesh &mesh = *volume.volumeMesh();
    bool matrixSent = false;
    for (int s = 0; s < mesh.surfaceCount; s++)
        addSurface(volume, mesh.surfaces[s], volume.material(), 0, matrix, matrixSent, walk);
}

// A Particles3D's layers (render/3d/particles/particle_quads.h). The particles' space into the camera's view, camera-
// relative: the world's (R^-1, -R^-1 c), or the node's (R^-1 B, R^-1 (o - c)) for local particles.
void drawParticles(const Particles3D &particles, const Walk &walk)
{
    Transform3D toView{walk.view.inverseRotation, walk.view.inverseRotation * -walk.view.origin};
    if (particles.localCoords)
    {
        const Transform3D &g = particles.globalTransform();
        toView = {walk.view.inverseRotation * g.basis, walk.view.inverseRotation * (g.origin - walk.view.origin)};
    }
    ParticleQuadCounts &total = walk.later->particles;
    for (int i = 0; i < Particles3D::MAX_LAYERS; i++)
    {
        ParticleEmitter &layer = particles.layer(i);
        if (!layer.data() || layer.alive() == 0)
            continue;
        const ParticleQuadCounts c =
            particle_quads::write(layer, toView, ParticleTexture{particles.layerTexture(i)}, true, walk.list);
        total.quads += c.quads;
        total.begins += c.begins;
        total.words += c.words;
        total.leftOut += c.leftOut;
    }
}

// One Sprite3D through `writer` (render/3d/world_sprite_quads.h), counted in the frame's totals.
void drawSprite(const Sprite3D &sprite, WorldSpriteWriter &writer, const Walk &walk)
{
    WorldSprite s;
    if (sprite.worldSprite(walk.view.inverseRotation, walk.view.origin, walk.upright, s))
        writer.add(s);
    else
        walk.later->sprites.leftOut++;
}

void countSprites(const WorldSpriteWriter &writer, const Walk &walk)
{
    SpriteQuadCounts &total = walk.later->sprites;
    total.quads += writer.quads();
    total.begins += writer.begins();
    total.leftOut += writer.leftOut();
}

// A Sky3D's meshes (drawSky): in tree order, none culled or sorted.
void addSkyMeshes(const Node &node, const Walk &walk)
{
    if (const Node3D *n3 = node.as<Node3D>(); n3 && !n3->isVisibleInTree())
        return;
    MeshMatrix matrix;
    const Skeleton3D *skeleton = nullptr;
    if (const MeshInstance3D *instance = node.as<MeshInstance3D>())
        if (const Mesh *mesh = instance->mesh;
            mesh && (mesh->boneCount == 0 || (skeleton = skeletonFor(*instance, *mesh))) &&
            meshMatrix(walk.view, *instance, instance->drawnSplit, mesh->scaleShift, matrix))
            drawInstance(*instance, skeleton, matrix, walk);
    for (const Node &child : node.children())
        addSkyMeshes(child, walk);
}

// The sky first: seen from its own origin (the camera's turn only) through the camera's projection made
// atTheBack, then the camera's projection back from the stack (the DS keeps one; drawHalf narrows both).
void drawSky(const Sky3D &sky, const ViewPoint &camera, bool wBuffer, const Walk &walk)
{
    GeometryList &list = walk.list;
    list.matrixMode(GxMatrixMode::Projection);
    list.matrixPush();
    list.viewProjection(camera.projection.atTheBack(wBuffer ? camera.zFar : fx12(1)).toGx());
    list.matrixMode(GxMatrixMode::PositionVector);
    const CameraView fromSky{walk.view.inverseRotation, sky.globalPosition()};
    const Walk skyWalk{fromSky,       walk.scene, walk.table,     walk.ambient, walk.list, walk.owners,
                       walk.viewports, false,     walk.viewPoint, walk.later,   walk.outlines, walk.upright};
    addSkyMeshes(sky, skyWalk);
    list.matrixMode(GxMatrixMode::Projection);
    list.matrixPop();
    list.matrixMode(GxMatrixMode::PositionVector);
}

void addMeshes(const Node &node, const Walk &walk)
{
    const uint16_t kinds = kind3D::of(node);
    if (const Node3D *n3 = kind3D::as<Node3D>(node, kinds, kind3D::NODE_3D); n3 && !n3->isVisibleInTree())
        return; // hidden: its subtree too
    if (kinds & kind3D::SKY)
        return; // drawn by drawSky
    if (const MeshInstance3D *instance = kind3D::as<MeshInstance3D>(node, kinds, kind3D::MESH))
    {
        MeshMatrix matrix;
        const Skeleton3D *skeleton = nullptr;
        if (const Mesh *mesh = instance->mesh;
            mesh && (mesh->boneCount == 0 || (skeleton = skeletonFor(*instance, *mesh))) &&
            meshMatrix(walk.view, *instance, instance->drawnSplit, mesh->scaleShift, matrix))
        {
            bool translucent = false, shadow = false;
            for (int s = 0; s < mesh->surfaceCount; s++)
            {
                translucent = translucent || translucentMaterial(instance->material(s));
                shadow = shadow || instance->material(s).shadowVolume;
            }
            Later &later = *walk.later;
            if (walk.culling && !skeleton && !meshInView(mesh->bounds, mesh->scaleShift, matrix, walk.viewPoint))
                later.culled++;
            else if ((translucent || shadow) && later.count < MAX_SORTED_TRANSLUCENT)
                later.meshes[later.count++] =
                    DeferredMesh{instance, nullptr, skeleton, nullptr, matrix.loaded.origin.z, shadow};
            else
                drawInstance(*instance, skeleton, matrix, walk);
        }
    }
    else if (const Particles3D *particles = kind3D::as<Particles3D>(node, kinds, kind3D::PARTICLES);
             particles && particles->aliveCount() > 0)
    {
        // Ordered by its origin; translucent layers among the translucent meshes, opaque (Cutout) ones now.
        const fx12 depth = (walk.view.inverseRotation * (particles->globalPosition() - walk.view.origin)).z;
        Later &later = *walk.later;
        if (!particles->translucent())
            drawParticles(*particles, walk);
        else if (later.count < MAX_SORTED_TRANSLUCENT)
            later.meshes[later.count++] = DeferredMesh{nullptr, nullptr, nullptr, particles, depth, false};
    }
    else if (const Sprite3D *sprite = kind3D::as<Sprite3D>(node, kinds, kind3D::SPRITE))
    {
        // Opaque ones together after the walk, see-through ones among the translucent meshes by the pivot;
        // past either list's room, drawn now on their own.
        Later &later = *walk.later;
        if (!sprite->translucent() && later.opaqueSpriteCount < MAX_OPAQUE_SPRITES)
            later.opaqueSprites[later.opaqueSpriteCount++] = sprite;
        else if (sprite->translucent() && later.count < MAX_SORTED_TRANSLUCENT)
        {
            const fx12 depth = (walk.view.inverseRotation * (sprite->globalPosition() - walk.view.origin)).z;
            later.meshes[later.count++] = DeferredMesh{nullptr, nullptr, nullptr, nullptr, depth, false, sprite};
        }
        else
        {
            WorldSpriteWriter writer(walk.list);
            drawSprite(*sprite, writer, walk);
            writer.finish();
            countSprites(writer, walk);
        }
    }
    else if (const ShadowVolume3D *volume = kind3D::as<ShadowVolume3D>(node, kinds, kind3D::SHADOW_VOLUME))
    {
        MeshMatrix matrix;
        Later &later = *walk.later;
        if (const Mesh *mesh = volume->volumeMesh();
            mesh && meshMatrix(walk.view, *volume, volume->drawnSplit, mesh->scaleShift, matrix))
        {
            if (walk.culling && !meshInView(mesh->bounds, mesh->scaleShift, matrix, walk.viewPoint))
                later.culled++;
            else if (later.count < MAX_SORTED_TRANSLUCENT)
                later.meshes[later.count++] = DeferredMesh{nullptr, volume, nullptr, nullptr, matrix.loaded.origin.z, true};
            // (past the limit it's left out: drawn among the solid meshes it would darken the wrong ones)
        }
    }
    for (const Node &child : node.children())
        addMeshes(child, walk);
}

// Whether `a` is drawn after `b`: shadow volumes first (each darkens the solid surfaces only), then
// farthest first.
bool drawnAfter(const DeferredMesh &a, const DeferredMesh &b)
{
    if (a.shadow != b.shadow)
        return b.shadow;
    return a.depth > b.depth;
}

// The opaque Sprite3Ds the walk kept, in one run.
void addOpaqueSprites(const Walk &walk)
{
    Later &later = *walk.later;
    if (later.opaqueSpriteCount == 0)
        return;
    WorldSpriteWriter writer(walk.list);
    for (int i = 0; i < later.opaqueSpriteCount; i++)
        drawSprite(*later.opaqueSprites[i], writer, walk);
    writer.finish();
    countSprites(writer, walk);
}

// The shadow volumes, then the translucent meshes farthest first (an insertion sort: stable, and few of
// them). See-through sprites next to each other in that order share a run.
void addTranslucent(const Walk &walk)
{
    Later &later = *walk.later;
    for (int i = 1; i < later.count; i++)
    {
        const DeferredMesh m = later.meshes[i];
        int j = i;
        for (; j > 0 && drawnAfter(later.meshes[j - 1], m); j--)
            later.meshes[j] = later.meshes[j - 1];
        later.meshes[j] = m;
    }
    for (int i = 0; i < later.count; i++)
    {
        const DeferredMesh &m = later.meshes[i];
        MeshMatrix matrix;
        if (m.sprite)
        {
            WorldSpriteWriter writer(walk.list);
            for (; i < later.count && later.meshes[i].sprite; i++)
                drawSprite(*later.meshes[i].sprite, writer, walk);
            i--; // the loop's own step moves past the last sprite
            writer.finish();
            countSprites(writer, walk);
        }
        else if (m.particles)
            drawParticles(*m.particles, walk);
        else if (m.volume)
        {
            if (meshMatrix(walk.view, *m.volume, m.volume->drawnSplit, m.volume->volumeMesh()->scaleShift, matrix))
                drawVolume(*m.volume, matrix, walk);
        }
        else if (meshMatrix(walk.view, *m.instance, m.instance->drawnSplit, m.instance->mesh->scaleShift, matrix))
            drawInstance(*m.instance, m.skeleton, matrix, walk);
    }
}

// The screen's registers from its environment (or the defaults).
void setRegisters(const ScreenEnvironment &env, const ViewPoint &camera, ShadeTable table, ThreeDState &out)
{
    uint16_t control = gx_control::DEFAULT;
    const int clearAlpha = alpha5(env.clearColor);
    out.clearColor = gxClearColor(env.clearColor.value, clearAlpha, 0, env.fogEnabled && clearAlpha > 0);
    if (env.fogEnabled)
    {
        DepthRange range;
        range.wBuffer = env.wBuffer;
        range.orthographic = camera.orthographic;
        range.zNear = camera.zNear;
        range.zFar = camera.zFar;
        const FogRegisters &fog = fog_table::fogForCached(env.fogDepthBegin, env.fogDepthEnd, range);
        control = uint16_t(control | gx_control::FOG | uint16_t(fog.shift & 15) << 8);
        out.fogColor = uint32_t(env.fogLightColor.value & 0x7FFF) | uint32_t(alpha5(env.fogLightColor)) << 16;
        out.fogOffset = fog.offset;
        for (int i = 0; i < 32; i++)
            out.fogTable[i] = fog.density[i];
    }
    if (env.edgeMarking)
        control |= gx_control::EDGE_MARKING;
    for (uint16_t &c : out.edgeColors)
        c = uint16_t(env.edgeColor.value & 0x7FFF);
    if (env.antialiasing)
        control |= gx_control::ANTIALIASING;
    const int threshold = levelIndex(env.alphaScissorThreshold);
    if (threshold > 0)
    {
        control |= gx_control::ALPHA_TEST;
        out.alphaTestReference = uint8_t(threshold > 30 ? 30 : threshold - 1); // alpha below the threshold hidden
    }
    else
        out.alphaTestReference = 0;
    if (table == ShadeTable::Toon)
        toonBands(env.toonShadowColor.value, env.toonLightColor.value, env.toonThreshold, out.toonTable);
    else if (table == ShadeTable::Highlight)
    {
        control |= gx_control::HIGHLIGHT;
        highlightRamp(env.highlightColor.value, env.highlightThreshold, out.toonTable);
    }
    out.control = control;
}

} // namespace

bool splitRotationScale(const Basis &basis, Basis &rotation, Vector3 &scale)
{
    scale = {basis.x.length(), basis.y.length(), basis.z.length()};
    if (scale.x == 0 || scale.y == 0 || scale.z == 0)
        return false;
    rotation = {basis.x / scale.x, basis.y / scale.y, basis.z / scale.z};
    return true;
}

CameraView cameraView(const Transform3D &camera)
{
    Basis rotation;
    Vector3 scale;
    if (!splitRotationScale(camera.basis, rotation, scale))
        rotation = Basis{}; // a camera scaled to nothing: looks straight ahead
    return {rotation.transposed(), camera.origin};
}

bool meshMatrix(const CameraView &view, const Transform3D &mesh, int scaleShift, MeshMatrix &out)
{
    Basis rotation;
    if (!splitRotationScale(mesh.basis, rotation, out.scale))
        return false;
    out.loaded = {view.inverseRotation * rotation, view.inverseRotation * (mesh.origin - view.origin)};
    out.scale *= 1 << scaleShift;
    return true;
}

bool meshMatrix(const CameraView &view, const Node3D &node, RotationScaleCache &split, int scaleShift, MeshMatrix &out)
{
    const Transform3D &mesh = node.globalTransform();
    if (split.stamp == 0 || split.stamp != node.transformStamp())
    {
        split.valid = splitRotationScale(mesh.basis, split.rotation, split.scale);
        split.stamp = node.transformStamp();
    }
    if (!split.valid)
        return false;
    out.loaded = {view.inverseRotation * split.rotation, view.inverseRotation * (mesh.origin - view.origin)};
    out.scale = split.scale * (1 << scaleShift);
    return true;
}

bool prepareCulling(const Projection &projection)
{
    uint32_t words[48];
    GeometryList tests(words, 48);
    tests.prepareBoxTests();
    tests.matrixMode(GxMatrixMode::Projection);
    tests.matrixLoad(projection.toGx());
    tests.matrixMode(GxMatrixMode::Position); // meshInView loads only the position matrix
    return platform::runGeometryTests(tests.words(), tests.wordCount()).ran;
}

namespace {

// A mesh's box through the box test, after prepareCulling; with `centre`, its centre through the position
// test too (results.position).
GxTestResults testBox(const AABB &bounds, int scaleShift, const MeshMatrix &matrix, bool centre)
{
    // The box in the stored vertices' units (the model's >> scaleShift), then a quarter of that with the
    // scale four times larger: a mesh may fill -8 .. 8, and corner + size must stay within 16 bits.
    // Rounded outward, so the box never shrinks.
    const int shift = scaleShift + 2;
    const auto low = [shift](fx12 v) { return v.raw() >> shift; };
    const auto high = [shift](fx12 v) { return -(-v.raw() >> shift); };
    const Vector3 e = bounds.end();
    const int32_t x = low(bounds.position.x), y = low(bounds.position.y), z = low(bounds.position.z);
    const int32_t w = high(e.x) - x, h = high(e.y) - y, d = high(e.z) - z;
    uint32_t words[48];
    GeometryList tests(words, 48);
    tests.matrixLoad(matrix.loaded.toGx());
    tests.matrixScale(matrix.scale * 4);
    tests.boxTest(x, y, z, w, h, d);
    if (centre)
        tests.positionTest({fx12::fromRaw(x + w / 2), fx12::fromRaw(y + h / 2), fx12::fromRaw(z + d / 2)});
    return platform::runGeometryTests(tests.words(), tests.wordCount());
}

struct PickHit
{
    MeshInstance3D *instance = nullptr;
    bool around = false; // the box encloses the pick line: behind every other hit
    int32_t depth = 0;   // its centre's clip z
};

bool nearer(const PickHit &a, const PickHit &b)
{
    return a.around != b.around ? !a.around : a.depth < b.depth;
}

void pickMeshes(Node &node, const CameraView &view, Vector3 viewPoint, int layers, PickHit &best, bool &ran)
{
    if (const Node3D *n3 = node.as<Node3D>(); n3 && (!n3->isVisibleInTree() || node.as<Sky3D>()))
        return; // (the sky is behind everything: never picked)
    if (MeshInstance3D *instance = node.as<MeshInstance3D>(); instance && (instance->layers & layers))
    {
        MeshMatrix matrix;
        if (const Mesh *mesh = instance->mesh; mesh && meshMatrix(view, *instance, instance->drawnSplit, mesh->scaleShift, matrix))
        {
            const GxTestResults r = testBox(mesh->bounds, mesh->scaleShift, matrix, true);
            ran = ran && r.ran;
            PickHit hit{instance, !r.boxInside, r.position[2]};
            if (r.ran && (r.boxInside || viewPointInBox(mesh->bounds, mesh->scaleShift, matrix, viewPoint)) &&
                (!best.instance || nearer(hit, best)))
                best = hit;
        }
    }
    for (Node &child : node.children())
        pickMeshes(child, view, viewPoint, layers, best, ran);
}

} // namespace

bool meshInView(const AABB &bounds, int scaleShift, const MeshMatrix &matrix, Vector3 viewPoint)
{
    const GxTestResults r = testBox(bounds, scaleShift, matrix, false);
    return !r.ran || r.boxInside || viewPointInBox(bounds, scaleShift, matrix, viewPoint);
}

Vector2 screenToNdc(Vector2 screenPoint)
{
    return {screenPoint.x * 2 / 256 - 1, 1 - screenPoint.y * 2 / 192};
}

Projection pickProjection(const Projection &projection, Vector2 screenPoint, int width, int height)
{
    const Vector2 c = screenToNdc(screenPoint);
    const fx12 sx = fx12(256) / width, sy = fx12(192) / height;
    Projection p = projection;
    for (Vector4 *column : {&p.x, &p.y, &p.z, &p.w})
    {
        column->x = sx * (column->x - c.x * column->w);
        column->y = sy * (column->y - c.y * column->w);
    }
    return p;
}

MeshInstance3D *pick(Node &root, const ViewPoint &view, Vector2 screenPoint, int layers)
{
    if (!prepareCulling(pickProjection(view.projection, screenPoint, PICK_PIXELS, PICK_PIXELS)))
        return nullptr;
    const Vector2 ndc = screenToNdc(screenPoint);
    const Vector3 middle = view.projection.pointAtDepth(ndc.x, ndc.y, (view.zNear + view.zFar) / 2);
    PickHit best;
    bool ran = true;
    pickMeshes(root, cameraView(view.transform), middle, layers, best, ran);
    return ran ? best.instance : nullptr;
}

bool viewPointInBox(const AABB &bounds, int scaleShift, const MeshMatrix &matrix, Vector3 viewPoint)
{
    // The point in the camera's view, taken back through the mesh's matrix: R^-1 (q - t), divided by the
    // node's own scale (matrix.scale is it times 2^scaleShift).
    const Vector3 d = matrix.loaded.basis.transposed() * (viewPoint - matrix.loaded.origin);
    const Vector3 model{d.x * (1 << scaleShift) / matrix.scale.x, d.y * (1 << scaleShift) / matrix.scale.y,
                        d.z * (1 << scaleShift) / matrix.scale.z};
    return bounds.hasPoint(model);
}

GxMatrix4x4 textureMatrix(int width, int height, Vector2 scale, Vector2 offset)
{
    // S' = (S m0 + T m4 + m8 + m12) >> 12 in 1.11.4 (GBATEK, mode 1). S is u x 4096, so m0 =
    // width x 16 texels-in-sixteenths x scale / 4096 = scale.raw x width / 256; the offset, in
    // m12, is offset x width x 16, shifted up by 12.
    auto clamp32 = [](int64_t v) {
        return int32_t(v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : v);
    };
    GxMatrix4x4 m;
    m.words[0] = clamp32(int64_t(scale.x.raw()) * width / 256);
    m.words[5] = clamp32(int64_t(scale.y.raw()) * height / 256);
    m.words[10] = 4096;
    m.words[15] = 4096;
    m.words[12] = clamp32(int64_t(offset.x.raw()) * width * 16);
    m.words[13] = clamp32(int64_t(offset.y.raw()) * height * 16);
    return m;
}

void toonBands(uint16_t shadow, uint16_t light, fx12 threshold, uint16_t table[32])
{
    const int split = levelIndex(threshold);
    for (int i = 0; i < 32; i++)
        table[i] = uint16_t((i < split ? shadow : light) & 0x7FFF);
}

void highlightRamp(uint16_t colour, fx12 threshold, uint16_t table[32])
{
    const int start = levelIndex(threshold);
    for (int i = 0; i < 32; i++)
    {
        if (i <= start || start >= 31)
        {
            table[i] = 0;
            continue;
        }
        const int level = (i - start) * 31 / (31 - start); // 0..31 across the ramp
        table[i] = addProduct(0, colour, rgb15(level, level, level));
    }
}

MeshLook meshLook(const StandardMaterial3D &m, uint8_t lights, ShadeTable table, uint16_t ambient,
                  const AlbedoTexture &texture, const AlbedoTexture &solid)
{
    MeshLook look;
    const int alpha = alpha5(m.albedoColor);
    if (alpha == 0 && !m.wireframe)
    {
        look.drawn = false;
        return look;
    }
    GxPolygonAttributes &a = look.attributes;
    a.alpha = uint8_t(m.wireframe ? 0 : alpha);
    a.id = uint8_t(m.polygonId & 63);
    a.fog = m.fog;
    a.depthEqual = m.depthTestEqual;
    a.translucentDepth = m.depthDrawTranslucent;
    a.front = m.cullMode != CullMode::Front;
    a.back = m.cullMode != CullMode::Back;

    const bool usesTable = (m.shadingMode == ShadingMode::Toon && table == ShadeTable::Toon) ||
                           (m.shadingMode == ShadingMode::Highlight && table == ShadeTable::Highlight);
    const uint16_t albedo = uint16_t(m.albedoColor.value & 0x7FFF);
    if (m.shadowVolume)
    {
        // The shadow pass's attributes; addSurface sends the mask first (ID 0, back faces). A shadow polygon
        // must be see-through (31 would put it among the solid ones, before the surfaces it darkens).
        a.mode = GxPolygonMode::Shadow;
        a.alpha = uint8_t(alpha > 30 ? 30 : alpha);
        a.id = uint8_t(a.id == 0 ? 1 : a.id);
        a.front = true;
        a.back = false;
        a.lights = 0;
        look.diffuse = albedo;
        look.diffuseAsColor = true;
        look.emission = albedo; // after a NORMAL in the mesh's commands
        return look;            // untextured
    }
    if (m.shadingMode == ShadingMode::Unshaded)
    {
        a.lights = 0;
        look.diffuse = albedo; // the vertex colour now (bit 15), and after any NORMAL (the emission)
        look.diffuseAsColor = true;
        look.emission = addProduct(m.emission.value, albedo, WHITE);
    }
    else if (usesTable)
    {
        // Lit white: the vertex red is the light level, the table's index.
        a.lights = lights;
        a.mode = GxPolygonMode::ToonHighlight;
        look.diffuse = WHITE;
        look.specular = uint16_t(m.specular.value & 0x7FFF);
        look.emission = addProduct(m.emission.value, WHITE, ambient);
    }
    else // Lambert (and a Toon / Highlight material that lost the table)
    {
        a.lights = lights;
        look.diffuse = albedo;
        look.specular = uint16_t(m.specular.value & 0x7FFF);
        look.emission = addProduct(m.emission.value, albedo, ambient);
    }

    if (texture.ready)
    {
        look.textured = true;
        const uint32_t keep = texture.imageParameter & ~(0xFu << 16 | 3u << 30); // offset, size, format, colour 0
        look.imageParameter = keep | uint32_t(m.textureRepeat) << 16 | uint32_t(m.textureRepeat) << 17 |
                              uint32_t(GxTexCoordSource::TexCoord) << 30;
        look.paletteParameter = texture.paletteParameter;
        look.textureMatrix = textureMatrix(texture.width, texture.height, m.uv1Scale, m.uv1Offset);
    }
    else if (usesTable && solid.ready && albedo != WHITE)
    {
        look.textured = true;
        look.imageParameter = solid.imageParameter;
        look.paletteParameter = solid.paletteParameter;
        look.textureMatrix = textureMatrix(8, 8, Vector2{1, 1}, Vector2{0, 0});
    }
    return look;
}

ViewportTextures collectViewports(Node &root, int textureSlot)
{
    ViewportTextures out;
    out.textureSlot = textureSlot;
    collect(root, out);
    return out;
}

AlbedoTexture viewportTexture(int textureSlot, int index)
{
    GxTextureImage image;
    image.offset = textureSlot * 128 * 1024 + index * VIEWPORT_BYTES;
    image.width = image.height = VIEWPORT_SIZE;
    image.format = uint8_t(TexelFormat::Direct);
    AlbedoTexture a;
    a.ready = true;
    a.imageParameter = gxTextureImage(image);
    a.width = a.height = VIEWPORT_SIZE;
    return a;
}

Frame3D build(const Node &root, GeometryList &list, ThreeDState &out, const ViewPoint *view, CallOwners owners,
              const ViewportTextures *viewports)
{
    Frame3D frame;
    ViewPoint seen;
    if (view)
        seen = *view;
    else if (const Camera3D *camera = Camera3D::currentIn(root))
    {
        seen.transform = camera->globalTransform();
        seen.projection = camera->cameraProjection();
        seen.orthographic = camera->projection == CameraProjection::Orthogonal;
        seen.zNear = camera->zNear;
        seen.zFar = camera->zFar;
        view = &seen;
    }
    Scene3D scene;
    survey(root, scene);
    static const ScreenEnvironment defaults; // an environment's defaults where the scene has none
    const ScreenEnvironment &env = scene.environment ? *scene.environment : defaults;
    frame.table = scene.toon ? ShadeTable::Toon : scene.highlight ? ShadeTable::Highlight : ShadeTable::None;
    frame.wBuffer = env.wBuffer;
    if (!view)
    {
        frame.table = ShadeTable::None;
        out.control = gx_control::DEFAULT;
        out.clearColor = 0;
        return frame;
    }
    frame.hasCamera = true;
    setRegisters(env, *view, frame.table, out);
    if (view->size > 0) // a SubViewport's picture: opaque, in the top left square (VIEWPORT counts y from the bottom)
    {
        out.clearColor |= 31u << 16;
        list.viewport(0, 192 - view->size, view->size - 1, 191);
        // Its background is also a solid quad at the back, in the list itself: a transparent pixel would be a
        // see-through texel, and with the clear colour alone the DS showed the TV's white body through its screen
        // (3D-16; why not yet measured). Identity matrices: the quad is in clip space, just inside the far plane.
        list.matrixMode(GxMatrixMode::Projection);
        list.matrixIdentity();
        list.matrixMode(GxMatrixMode::PositionVector);
        list.matrixIdentity();
        list.polygonAttributes(GxPolygonAttributes{});
        list.textureImage(0);
        list.color(uint16_t(out.clearColor & 0x7FFF));
        list.begin(GxPrimitive::Quads);
        const fx12 back = fx12::fromRaw(4095); // 4095 / 4096: in front of the far plane, behind everything else
        for (Vector3 v : {Vector3{-1, -1, back}, Vector3{1, -1, back}, Vector3{1, 1, back}, Vector3{-1, 1, back}})
            list.vertex(v);
        list.end();
        list.matrixMode(GxMatrixMode::Projection);
        list.matrixLoad(view->projection.toGx());
    }
    else
    {
        list.screenView(view->projection.toGx()); // (multipass draws halves of it: GeometryList::drawHalf)
        DepthRange range;
        range.wBuffer = env.wBuffer;
        range.orthographic = view->orthographic;
        range.zNear = view->zNear;
        range.zFar = view->zFar;
        if (scene.rearPlane && scene.rearPlane->write(range, env.fogEnabled))
        {
            out.control |= gx_control::REAR_PLANE_BITMAP;
            out.rearPlaneOffset = scene.rearPlane->hardwareOffset();
        }
    }

    const CameraView cv = cameraView(view->transform);
    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixIdentity(); // the lights' directions are in the camera's view already
    for (int i = 0; i < scene.lightCount; i++)
    {
        list.lightVector(i, cv.inverseRotation * scene.lights[i]->direction());
        list.lightColor(i, scene.lights[i]->hardwareColor());
    }
    Later later;
    OutlineGroups outlines;
    const Walk walk{cv,       scene,     frame.table, uint16_t(env.ambientLightColor.value & 0x7FFF),
                    list,     owners,    viewports,   prepareCulling(view->projection),
                    Vector3{0, 0, -(view->zNear + view->zFar) / 2}, &later, &outlines,
                    Sprite3D::uprightAxes(cv.inverseRotation)};
    if (scene.sky)
        drawSky(*scene.sky, *view, env.wBuffer, walk);
    addMeshes(root, walk);
    addOpaqueSprites(walk);
    addTranslucent(walk);
    for (int g = 0; g < 8; g++)
        if (outlines.taken >> g & 1)
            out.edgeColors[g] = outlines.colours[g];
    frame.translucent = later.count > 0;
    frame.culled = later.culled;
    frame.particles = later.particles;
    frame.sprites = later.sprites;
    // A group both an outline colour and a plain polygonId use shows the outline colour on both.
    frame.outlinesLeftOut = outlines.leftOut;
    for (int g = 0; g < 8; g++)
        frame.outlinesLeftOut += (outlines.taken & outlines.plain) >> g & 1;
    return frame;
}

} // namespace renderer_3d
