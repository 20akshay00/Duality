// Tests for Sprite3D and AnimatedSprite3D (G10): the quad's corners in each billboard mode, the size
// Camera3D::pixelSizeAt gives, pixel-exact drawing, hiding behind a mesh, see-through sprites, the
// texture's quad form held while in the tree, and frames played from the art's animations. Drawn through
// the 3D renderer and the PC model of the 3D hardware.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/sprites/animated_sprite3d.h"
#include "duality/nodes/3d/sprites/sprite3d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"
#include "duality/platform/vram_recipe.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

constexpr int QUARTER_TURN = 8192; // binary radians
constexpr int TWELFTH_TURN = 2731; // 30 degrees

void fillOne(Canvas &c)
{
    for (int y = 0; y < c.height; y++)
        for (int x = 0; x < c.width; x++)
            c.set(x, y, 1);
}
Texture tallTexture = Texture::procedural("test/sprite3d_tall", 8, 16, fillOne); // 8bpp, entry 1 everywhere

// A 4bpp 8x8 texture with 3 frames: Walk = frames 0-2 (2, 1, 1 ticks).
const uint16_t PALETTE[] = {31};
const uint8_t TILES[3 * 32] = {};
const uint16_t TICKS[] = {2, 1, 1};
const TextureAnimation ANIMS[] = {{"Walk", 0, 3, AnimationDirection::Forward}};
const TextureData DATA{SpriteFormat::Bpp4, 8, 8, 1, 3, PALETTE, TILES, TICKS, 1, ANIMS};
Texture walkTexture = Texture::fromData("test/sprite3d_walk", DATA);

ScreenPlan threeDPlan()
{
    ScreenPlan p;
    p.roles[0] = LayerRole::ThreeD;
    p.roles[2] = p.roles[3] = LayerRole::Off;
    return p;
}

// The 3D recipe (3D texture memory) for the test's lifetime.
struct ThreeDMemory
{
    ThreeDMemory() { screen_plan::change(VramRecipe::threeD(), threeDPlan(), ScreenPlan::standard()); }
    ~ThreeDMemory() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }
};

// A camera at the origin looking along -z, and a sprite of the tall texture standing 4 m ahead, pixel-
// exact there, tinted red.
struct SpriteScene
{
    Node root;
    Camera3D camera;
    Sprite3D sprite;
    SceneTree tree;

    SpriteScene()
    {
        sprite.setTexture(&tallTexture);
        sprite.position = {0, 0, -4};
        sprite.pixelSize = camera.pixelSizeAt(4);
        sprite.modulate = Color(rgb15(31, 0, 0));
        root.addChild(camera);
        root.addChild(sprite);
        tree.setRoot(root);
        tree.propagate();
    }
};

struct Drawn
{
    uint32_t words[8192];
    GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    GeometryEngine geometry;
    ThreeDState registers;
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> palettes = std::vector<uint16_t>(48 * 1024);
    RenderingEngine rendering;
    renderer_3d::Frame3D frame;

    void draw(Node &root)
    {
        list.clear();
        frame = renderer_3d::build(root, list, registers);
        GxSwap swap;
        swap.manualSort = frame.translucent;
        swap.wBuffer = frame.wBuffer;
        list.finish(swap);
        geometry.run(list);
        // The texture memory as written (the test platform keeps the bytes).
        for (const auto &[offset, value] : host_platform::counters().textureBytes)
            texels[size_t(offset)] = value;
        for (const auto &[offset, value] : host_platform::counters().texturePalette)
            palettes[size_t(offset / 2)] = value;
        rendering.render(geometry.polygons(), registers, texels.data(), palettes.data());
    }
    // Pixels drawn in a row (y) or a column (x) of the screen.
    int inRow(int y) const
    {
        int n = 0;
        for (int x = 0; x < 256; x++)
            n += rendering.pixel(x, y).alpha > 0;
        return n;
    }
    int inColumn(int x) const
    {
        int n = 0;
        for (int y = 0; y < 192; y++)
            n += rendering.pixel(x, y).alpha > 0;
        return n;
    }
};

bool red(const ThreeDPixel &p) { return p.r > 50 && p.g == 0 && p.b == 0 && p.alpha == 31; }
bool green(const ThreeDPixel &p) { return p.g > 50 && p.r == 0 && p.alpha == 31; }

bool within(fx12 a, fx12 b, int raw = 8) { return (a - b).raw() <= raw && (b - a).raw() <= raw; }
bool within(const Vector3 &a, const Vector3 &b, int raw = 8) { return within(a.x, b.x, raw) && within(a.y, b.y, raw) && within(a.z, b.z, raw); }

// The camera's inverted rotation after the tree placed it.
Basis inverseRotationOf(const Camera3D &camera) { return camera.globalTransform().basis.orthonormalized().transposed(); }

void setPaletteWhite()
{
    const uint16_t white = rgb15(31, 31, 31);
    render::setPalette(1, &white, 1);
}

} // namespace

// --- Corners -------------------------------------------------------------------------------------

TEST(sprite3d_upright_stays_standing_when_the_camera_looks_down)
{
    SpriteScene s;
    s.camera.rotation.x = -TWELFTH_TURN; // looking 30 degrees down
    s.camera.rotation.y = QUARTER_TURN / 2; // and turned 45 degrees left
    s.tree.propagate();
    const Basis inverse = inverseRotationOf(s.camera);
    const BillboardAxes upright = Sprite3D::uprightAxes(inverse);
    const BillboardAxes axes = s.sprite.axesInView(inverse, upright);
    // Taken back into the world: up is the world's up, across is level and square to the camera's view.
    const Basis rotation = inverse.transposed();
    CHECK(within(rotation * axes.upward, Vector3::UP));
    const Vector3 across = rotation * axes.across;
    CHECK(within(across.y, 0) && within(across.length(), 1));
    CHECK(within(across, rotation * Vector3::RIGHT, 16)); // the camera doesn't roll: its right is level
    // The camera is above it, so in the view the top is nearer the camera than the feet.
    WorldSprite w;
    CHECK(s.sprite.worldSprite(inverse, s.camera.globalPosition(), upright, w));
    Vector3 c[4];
    WorldSpriteWriter::corners(w, c);
    CHECK(c[0].z > c[3].z);
    CHECK(within((rotation * c[0]).y, fx12(16) * s.sprite.pixelSize));       // 16 texels tall in the world
    CHECK(within((rotation * c[1]).x - (rotation * c[0]).x, (rotation * Vector3::RIGHT).x * 8 * s.sprite.pixelSize, 64));
}

TEST(sprite3d_full_faces_the_camera_and_fixed_follows_the_node)
{
    SpriteScene s;
    s.camera.rotation.x = -TWELFTH_TURN;
    s.tree.propagate();
    const Basis inverse = inverseRotationOf(s.camera);
    const BillboardAxes upright = Sprite3D::uprightAxes(inverse);

    s.sprite.billboard = SpriteBillboard::Full; // the view's own x and y: flat to the screen
    BillboardAxes axes = s.sprite.axesInView(inverse, upright);
    CHECK(within(axes.across, Vector3::RIGHT) && within(axes.upward, Vector3::UP));
    WorldSprite w;
    CHECK(s.sprite.worldSprite(inverse, s.camera.globalPosition(), upright, w));
    Vector3 c[4];
    WorldSpriteWriter::corners(w, c);
    CHECK(c[0].z == 0 && c[3].z == 0); // all corners at the pivot's depth
    CHECK(within(c[0].x, -fx12(4) * s.sprite.pixelSize) && within(c[2].x, fx12(4) * s.sprite.pixelSize));
    CHECK(within(c[0].y, fx12(16) * s.sprite.pixelSize) && c[2].y == 0);

    s.sprite.billboard = SpriteBillboard::Fixed; // turned a quarter about y: its x along the world's -z
    s.sprite.rotation.y = QUARTER_TURN;
    s.sprite.scale = {2, 1, 1};
    s.tree.propagate();
    axes = s.sprite.axesInView(inverse, upright);
    const Basis rotation = inverse.transposed();
    CHECK(within(rotation * axes.across, Vector3{0, 0, -2}, 16));
    CHECK(within(rotation * axes.upward, Vector3::UP));

    s.sprite.billboard = SpriteBillboard::Upright; // the node's turn is ignored, its scale isn't
    axes = s.sprite.axesInView(inverse, upright);
    CHECK(within(axes.across, Vector3{2, 0, 0}, 16) && within(axes.upward.length(), 1));
}

TEST(sprite3d_offset_and_flips_move_the_picture_and_its_texels)
{
    SpriteScene s;
    s.sprite.billboard = SpriteBillboard::Full;
    s.sprite.offset = {4, -2}; // its left edge on the pivot, 2 texels sunk into the floor
    s.sprite.flipH = true;
    const Basis inverse = inverseRotationOf(s.camera);
    WorldSprite w;
    CHECK(s.sprite.worldSprite(inverse, s.camera.globalPosition(), Sprite3D::uprightAxes(inverse), w));
    CHECK(w.left == 0 && within(w.right, fx12(8) * s.sprite.pixelSize));
    CHECK(within(w.bottom, -fx12(2) * s.sprite.pixelSize) && within(w.top, fx12(14) * s.sprite.pixelSize));
    CHECK(w.flipH && !w.flipV && w.width == 8 && w.height == 16);
    CHECK(within(w.pivot, Vector3{0, 0, -4}));
}

TEST(sprite3d_is_mirrored_when_it_faces_the_cameras_left)
{
    SpriteScene s; // the node's +x (the art's right) along the world's +x, the camera looking along -z
    auto flipped = [&] {
        s.tree.propagate();
        const Basis inverse = inverseRotationOf(s.camera);
        WorldSprite w;
        CHECK(s.sprite.worldSprite(inverse, s.camera.globalPosition(), Sprite3D::uprightAxes(inverse), w));
        return w.flipH;
    };
    CHECK(!flipped());
    s.camera.rotation.y = 2 * QUARTER_TURN; // the camera goes round to look along +z: +x is now its left
    CHECK(flipped());
    s.sprite.rotation.y = 2 * QUARTER_TURN; // the node turned round too: facing the camera's right again
    CHECK(!flipped());
    s.sprite.flipH = true; // a manual mirror on top
    CHECK(flipped());
    s.sprite.flipH = false;
    s.sprite.rotation.y = QUARTER_TURN; // walking straight away from the camera: side-on, not mirrored
    CHECK(!flipped());
    s.sprite.rotation.y = 2 * QUARTER_TURN + 100; // just past side-on
    s.camera.rotation.y = 0;
    CHECK(flipped());
    s.sprite.billboard = SpriteBillboard::Fixed; // its own plane: never mirrored by the camera
    CHECK(!flipped());
}

// --- Size ----------------------------------------------------------------------------------------

TEST(camera_pixel_size_at_a_distance)
{
    Camera3D camera; // 75 degrees over 192 rows: 2 tan(37.5) / 192 = 0.007993 m a metre away
    CHECK(within(camera.pixelSizeAt(1), fx12::fromRaw(33), 1));
    CHECK(within(camera.pixelSizeAt(4), fx12::fromRaw(131), 1));
    camera.projection = CameraProjection::Orthogonal;
    camera.size = 6;
    CHECK(camera.pixelSizeAt(1) == camera.pixelSizeAt(50) && within(camera.pixelSizeAt(1), fx12(6) / 192, 1));
}

// --- Drawing -------------------------------------------------------------------------------------

TEST(sprite3d_at_its_reference_distance_is_pixel_exact)
{
    host_platform::reset();
    setPaletteWhite();
    ThreeDMemory memory;
    static Drawn d;
    SpriteScene s;
    // A quarter texel off the pixel grid, so no edge falls on a pixel's centre: exactly 8 x 16 pixels.
    s.sprite.position = {s.sprite.pixelSize / 4, s.sprite.pixelSize / 4, -4};
    s.tree.propagate();
    CHECK(tallTexture.quadReady());
    d.draw(s.root);
    CHECK(d.frame.sprites.quads == 1 && d.frame.sprites.begins == 1);
    CHECK(red(d.rendering.pixel(128, 88)));
    CHECK(d.inRow(88) == 8 && d.inColumn(128) == 16);
    CHECK(d.inRow(80) == 8 && d.inRow(95) == 8); // the top and bottom rows, whole
}

TEST(sprite3d_hides_behind_a_mesh_and_shows_in_front_of_it)
{
    host_platform::reset();
    setPaletteWhite();
    ThreeDMemory memory;
    static Drawn d;
    SpriteScene s;
    StandardMaterial3D look;
    look.shadingMode = ShadingMode::Unshaded;
    look.albedoColor = Color(rgb15(0, 31, 0));
    MeshInstance3D wall;
    wall.mesh = Mesh::find("BoxMesh");
    wall.materialOverride = &look;
    wall.position = {0, 0, -3}; // 1 m across, between the camera and the sprite
    s.root.addChild(wall);
    s.tree.propagate();
    d.draw(s.root);
    CHECK(green(d.rendering.pixel(128, 88)));

    s.sprite.position = {0, 0, -2}; // now in front of the wall
    s.sprite.pixelSize = s.camera.pixelSizeAt(2);
    s.tree.propagate();
    d.draw(s.root);
    CHECK(red(d.rendering.pixel(128, 88)));
    CHECK(green(d.rendering.pixel(128, 74))); // the wall above its head (rows 71 .. 121)
}

TEST(sprite3d_see_through_is_drawn_with_the_translucent_meshes_and_blends)
{
    host_platform::reset();
    setPaletteWhite();
    ThreeDMemory memory;
    static Drawn d;
    SpriteScene s;
    StandardMaterial3D look;
    look.shadingMode = ShadingMode::Unshaded;
    look.albedoColor = Color(rgb15(0, 31, 0));
    MeshInstance3D wall;
    wall.mesh = Mesh::find("BoxMesh");
    wall.materialOverride = &look;
    wall.position = {0, 0, -6}; // behind the sprite
    s.root.addChild(wall);
    s.sprite.modulate = Color(rgb15(31, 0, 0), 128);
    s.tree.propagate();
    d.draw(s.root);
    CHECK(d.frame.translucent && d.frame.sprites.quads == 1);
    const ThreeDPixel &p = d.rendering.pixel(128, 88);
    CHECK(p.r > 20 && p.g > 20); // red over green

    s.sprite.modulate.alpha = 0; // not drawn at all
    d.draw(s.root);
    CHECK(d.frame.sprites.quads == 0 && green(d.rendering.pixel(128, 88)));
}

TEST(sprite3d_holds_its_textures_quad_form_while_in_the_tree)
{
    host_platform::reset();
    ThreeDMemory memory;
    Node root;
    Sprite3D sprite;
    sprite.setTexture(&tallTexture);
    CHECK(!tallTexture.quadReady());
    root.addChild(sprite);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(tallTexture.quadReady());
    sprite.setTexture(&walkTexture); // swapped in the tree: the old one given back, the new one held
    CHECK(!tallTexture.quadReady() && walkTexture.quadReady());
    root.removeChild(sprite);
    tree.propagate();
    CHECK(!walkTexture.quadReady());
}

// --- AnimatedSprite3D ----------------------------------------------------------------------------

TEST(animated_sprite3d_steps_through_its_animation)
{
    AnimatedSprite3D s;
    s.setTexture(&walkTexture);
    s.setAnimation("Walk");
    s.loop = false;
    SceneTree tree;
    tree.setRoot(s);
    std::vector<int> shown;
    for (int i = 0; i < 5; i++)
    {
        tree.process();
        shown.push_back(s.frame);
    }
    // 0 for two ticks, then 1, then 2, where a non-looping one stays.
    CHECK((shown == std::vector<int>{0, 1, 2, 2, 2}));
    CHECK(!s.playing);
    s.play(); // finished: starts over
    tree.process();
    CHECK(s.playing && s.frame == 0);
}
