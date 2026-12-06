// Paint (scenes/paint.scene.json): draw with the stylus on the bottom screen, and the same
// picture is the floor of the top screen, seen in perspective under a sunset. One canvas
// (CanvasTexture: a bitmap drawn at run time), shown twice: flat on the bottom screen's Bitmap
// layer, laid flat by a PerspectiveEffect on the top screen's (the scene's screen plan has a
// Bitmap layer named "Paint"). The sky behind the floor is a GradientEffect (the backdrop a
// colour per line), and the floor fogs into it.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/compositor/perspective_effect.h"
#include "duality/nodes/2d/drawn/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/render/textures/canvas_texture.h"

#include <algorithm>

/// The canvas both screens show (256 x 192, 48 KB).
inline CanvasTextureOf<256, 192> paintCanvas("paint");

/// The painter: the stylus paints, the camera circles the picture.
class Painter : public Node2D
{
    DL_NODE(Painter, Node2D)

public:
    /// The top screen's camera over the picture.
    NodeRef<PerspectiveEffect> camera;
    /// Shows the brush.
    NodeRef<Label> brush;

    void ready() override
    {
        setLook(rgb15(2, 2, 6));
        paintCanvas.clear();
        // Something to start from: ground with a grid (it shows the perspective), a border, a sun.
        paintCanvas.fill(0, 0, 256, 192, Color::rgb(3, 8, 6));
        for (int i = 0; i <= 256; i += 32)
            paintCanvas.fill(i, 0, 1, 192, Color::rgb(6, 16, 10));
        for (int i = 0; i <= 192; i += 32)
            paintCanvas.fill(0, i, 256, 1, Color::rgb(6, 16, 10));
        const Color border = Color::rgb(8, 10, 20);
        paintCanvas.fill(0, 0, 256, 4, border);
        paintCanvas.fill(0, 188, 256, 4, border);
        paintCanvas.fill(0, 0, 4, 192, border);
        paintCanvas.fill(252, 0, 4, 192, border);
        paintCanvas.circle(128, 96, 30, Color::rgb(31, 24, 6));
        paintCanvas.circle(128, 96, 36, Color::rgb(31, 12, 4), false);
        showBrush();
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("move_left") || input::pressed("move_right"))
        {
            colour_ = (colour_ + (input::pressed("move_right") ? 1 : COLOURS - 1)) % COLOURS;
            showBrush();
        }
        if (input::pressed("move_up") || input::pressed("move_down"))
        {
            size_ = std::clamp(size_ + (input::pressed("move_up") ? 2 : -2), 1, 15);
            showBrush();
        }
        if (input::pressed("swap"))
            paintCanvas.clear();

        // The stylus paints a line from where it was.
        const input::Touch &touch = input::touch();
        if (touch.held)
        {
            if (!drawing_)
                last_ = {touch.x, touch.y};
            paintCanvas.line(last_.x, last_.y, touch.x, touch.y, Color(COLOUR_LIST[colour_]), size_);
            last_ = {touch.x, touch.y};
        }
        drawing_ = touch.held;

        // The camera circles the picture's middle, looking at it.
        angle_ = (angle_ + 40) & 0x7FFF;
        camera->rotation = angle_;
        const fx12 s = sinFx(angle_), c = cosFx(angle_);
        camera->position = Vector2{128, 96} - Vector2{s, -c} * 150;
    }

private:
    static constexpr int COLOURS = 8;
    static constexpr uint16_t COLOUR_LIST[COLOURS] = {
        rgb15(31, 31, 31), rgb15(31, 6, 6),  rgb15(31, 20, 2),  rgb15(31, 31, 4),
        rgb15(6, 28, 8),   rgb15(4, 24, 31), rgb15(18, 8, 31), rgb15(2, 2, 4)};

    void showBrush()
    {
        brush->setColor(Color(COLOUR_LIST[colour_]));
        brush->format("brush %d: <> ^v", size_);
    }

    struct Point
    {
        int x = 0, y = 0;
    };
    Point last_;
    bool drawing_ = false;
    int colour_ = 1, size_ = 5, angle_ = 0;
};
