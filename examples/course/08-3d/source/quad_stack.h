// The quad stack (course chapter 8): many large quads over the same lines of the 3D picture, to
// find how much work one line can take. Each frame process() adds them to the frame's command
// list (tree()->geometry()) before the 3D nodes' own commands: one quad strip whose vertex pairs
// go left, right, left, ... over the same rectangle, so every quad covers it once more (the odd
// ones face away, so back faces are drawn too). Each pair is a little nearer than the one before,
// so the newest quad is the one you see; the rendering engine still has to work through every
// quad on every line it touches.
//
// The bottom screen (source/load_report.h) shows what the hardware says about it.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/tree/scene_tree.h" // tree()->geometry(): the frame's GeometryList

// What the report shows (the stack is on the top screen's tree, the report on the bottom's).
inline int stackQuads = 0;     // quads asked for
inline int stackDrawn = 0;     // quads that fitted in the command list
inline int stackWidth = 256;   // pixels
inline int stackHeight = 64;   // lines

/// Draws a stack of quads over the same lines, from the D-pad's count and size.
class QuadStack : public Node
{
    DL_NODE(QuadStack, Node)

public:
    /// How many quads the stack starts with (up to 2200).
    int startQuads = 64;

    void ready() override { stackQuads = startQuads; }

    void process() override
    {
        static constexpr int WIDTHS[] = {16, 32, 64, 128, 256};
        static constexpr int HEIGHTS[] = {16, 48, 96, 192};
        if (input::held("more"))
            stackQuads = stackQuads + 4 > MAX_QUADS ? MAX_QUADS : stackQuads + 4;
        if (input::held("fewer"))
            stackQuads = stackQuads < 4 ? 0 : stackQuads - 4;
        if (input::pressed("many_more"))
            stackQuads = stackQuads + 256 > MAX_QUADS ? MAX_QUADS : stackQuads + 256;
        if (input::pressed("many_fewer"))
            stackQuads = stackQuads < 256 ? 0 : stackQuads - 256;
        if (input::pressed("wider") && widthStep_ < 4)
            widthStep_++;
        if (input::pressed("narrower") && widthStep_ > 0)
            widthStep_--;
        if (input::pressed("taller"))
            heightStep_ = (heightStep_ + 1) % 4;
        stackWidth = WIDTHS[widthStep_];
        stackHeight = HEIGHTS[heightStep_];
        draw();
    }

private:
    // 2200 quads: past the 2048 polygons the hardware keeps, so the stack can show that too. A
    // pair is about 3.5 words of command list; the default 8192 words hold about 2150 of them
    // beside the 600 left for the 3D nodes.
    static constexpr int MAX_QUADS = 2200;

    void draw()
    {
        stackDrawn = 0;
        GeometryList *gx = tree()->geometry();
        if (!gx || stackQuads == 0)
            return;
        // Identity matrices: a vertex's x and y are the screen's, -1 to 1 (w stays 1).
        gx->viewport(0, 0, 255, 191);
        gx->matrixMode(GxMatrixMode::Projection);
        gx->matrixIdentity();
        gx->matrixMode(GxMatrixMode::PositionVector);
        gx->matrixIdentity();
        GxPolygonAttributes attributes;
        attributes.back = true; // every other quad of the strip faces away
        gx->polygonAttributes(attributes);
        gx->textureImage(0);

        // The rectangle, centred on line 120, in 4.12: x = -1 + 2 px / 256, y = 1 - 2 line / 192.
        const int top = 120 - stackHeight / 2 > 0 ? 120 - stackHeight / 2 : 0;
        const int bottom = top + stackHeight;
        const int left = (256 - stackWidth) / 2, right = left + stackWidth;
        const int32_t x0 = -4096 + left * 32, x1 = -4096 + right * 32;
        const int32_t y0 = 4096 - top * 8192 / 192, y1 = 4096 - bottom * 8192 / 192;

        gx->begin(GxPrimitive::QuadStrip);
        const int pairs = stackQuads + 1;
        for (int i = 0; i < pairs; i++)
        {
            if (gx->wordsLeft() < 600)
                break; // the rest of the list is the 3D nodes' (the report says how many were drawn)
            if (i % 32 == 0) // a new colour now and then, so the newest quads show a gradient
                gx->color(rgb15(8 + (i / 32) % 24, 31 - (i / 32) % 24, 20));
            // Nearer each pair: from 0.9 towards -0.9 (the depth test keeps the nearest).
            const int32_t z = 3686 - i * 3;
            const int32_t x = (i % 2 == 0) ? x0 : x1;
            gx->vertex(Vector3{fx12::fromRaw(x), fx12::fromRaw(y0), fx12::fromRaw(z)});
            gx->vertexXY(x, y1);
            if (i > 0)
                stackDrawn = i;
        }
        gx->end();
    }

    int widthStep_ = 4, heightStep_ = 1;
};
