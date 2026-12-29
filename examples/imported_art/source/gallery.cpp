// Gallery: imported art (phase 6, docs/learning/art.html).
//
// The textures come from art/ (Aseprite files, in subfolders), converted
// at build time; scenes/gallery.scene.json places them. Small sprites with few
// colours become 4bpp (top screen); detailed ones 8bpp with an extended palette
// (bottom screen). One procedural texture (drawn below) shows that the shared
// palette (extended palette 0) still works next to them.
//
// The robot spins: 4bpp sprites go through the affine hardware like 8bpp ones.
// robot_anim is an AnimatedSprite2D: its file's layers (Idle, Walk, Jump) are its
// animations; A switches to the next one.
// The labels at the bottom count the palette slots in use on each screen.
// Behind everything, two Background2D images (step 6c): a frame on the top
// screen, and on the bottom one a 1200x700 image that the D-pad scrolls (only
// the part on screen is in the layer's map; its 299 distinct tiles are in VRAM).

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/animated_sprite2d.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"

#include <algorithm>

// A procedural texture: a 16x16 checkerboard in the shared palette's colours 1 and 2.
void drawChecker(Canvas &c)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            c.set(x, y, ((x / 4) + (y / 4)) % 2 ? 1 : 2);
}

Texture checker = Texture::procedural("checker", 16, 16, drawChecker);

class Gallery : public Node2D
{
    DL_NODE(Gallery, Node2D)

public:
    NodeRef<Node2D> spinner;            // turns slowly
    NodeRef<AnimatedSprite2D> walker;   // A: its next animation
    NodeRef<Label> animLabel;           // ... whose name this shows
    NodeRef<Label> topSlots, bottomSlots;
    NodeRef<Background2D> scroller;     // the D-pad moves it, within its edges

    void ready() override
    {
        const uint16_t shared[] = {rgb15(31, 24, 6), rgb15(8, 12, 22)};
        render::setPalette(1, shared, 2); // the shared palette: extended palette 0
        render::setBackdrop(rgb15(6, 7, 10));
    }

    void process() override
    {
        spinner->rotation += 96;

        if (input::pressed(input::Button::A))
        {
            const Texture &t = *walker->texture();
            next_ = (next_ + 1) % t.animationCount();
            walker->play(t.animation(next_).name);
            animLabel->setText(t.animation(next_).name);
        }
        // Scroll: move the image the other way, keeping the screen inside it.
        const Texture &image = *scroller->texture();
        Vector2 &p = scroller->position;
        p.x += 3 * (int(input::held(input::Button::Left)) - int(input::held(input::Button::Right)));
        p.y += 3 * (int(input::held(input::Button::Up)) - int(input::held(input::Button::Down)));
        p.x = std::clamp(p.x, fx12(256 - image.width()), fx12(0));
        p.y = std::clamp(p.y, fx12(256 + 192 - image.height()), fx12(256)); // the bottom screen is world y 256..447

        // Palette slots in use (4bpp of 16, 8bpp of 15), per screen.
        topSlots->format("palettes: 4bpp %d/16, 8bpp %d/15", sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4),
                         sprite_palettes::used(Engine::Main, SpriteFormat::Bpp8));
        bottomSlots->format("palettes: 4bpp %d/16, 8bpp %d/15",
                            sprite_palettes::used(Engine::Sub, SpriteFormat::Bpp4),
                            sprite_palettes::used(Engine::Sub, SpriteFormat::Bpp8));
    }

private:
    int next_ = 1; // the scene starts on Walk, the texture's animation 1
};

DL_TYPE(Gallery, DL_FIELD(spinner), DL_FIELD(walker), DL_FIELD(animLabel), DL_FIELD(topSlots),
        DL_FIELD(bottomSlots), DL_FIELD(scroller));

// ---------------------------------------------------------------------------
// The camera scene (scenes/camera.scene.json, phase 13b): a walker the D-pad
// moves over the 1200x700 image, with a Camera2D following it across both
// screens. Start switches the camera between both screens and the top one.
// ---------------------------------------------------------------------------

#include "duality/nodes/2d/canvas/camera2d.h"

class Roamer : public Node2D
{
    DL_NODE(Roamer, Node2D)

public:
    NodeRef<Camera2D> camera;
    NodeRef<Label> modeLabel;
    fx12 speed = 3;

    void process() override
    {
        if (input::held(input::Button::Left))
            position.x -= speed;
        if (input::held(input::Button::Right))
            position.x += speed;
        if (input::held(input::Button::Up))
            position.y -= speed;
        if (input::held(input::Button::Down))
            position.y += speed;
        position.x = std::clamp(position.x, fx12(0), fx12(1200));
        position.y = std::clamp(position.y, fx12(0), fx12(700));
        if (input::pressed(input::Button::Start))
        {
            camera->screens = camera->screens == Screens::Both ? Screens::Top : Screens::Both;
            camera->resetSmoothing();
        }
        modeLabel->format("camera: %s   (%d, %d)", camera->screens == Screens::Both ? "Both" : "Top",
                          position.x.roundToInt(), position.y.roundToInt());
    }
};

DL_TYPE(Roamer, DL_FIELD(camera), DL_FIELD(modeLabel), DL_FIELD(speed));
