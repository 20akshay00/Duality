// Talk (scenes/talk.scene.json, the top screen on the 3D recipe): the dialogue system's frames
// (docs/dialogue-plan.md, D2b). A box drawn by a NinePatchRect holds a RichTextLabel; a speech
// bubble, a second NinePatchRect, rides a ScreenAnchor2D over a box walking to and fro in 3D,
// and grows and shrinks so its edges repeat at many sizes. Y: the line again. Start: hub.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// Walks the speaker, grows the bubble, and replays the line on Y (A would press the hub menu's focused button below).
class Talk : public Node2D
{
    DL_NODE(Talk, Node2D)

public:
    /// The one speaking: walks to and fro.
    NodeRef<MeshInstance3D> speaker;
    /// The bubble's frame: grows and shrinks.
    NodeRef<NinePatchRect> bubble;
    /// The box's line: revealed again on A.
    NodeRef<RichTextLabel> line;

    void ready() override
    {
        setLook(rgb15(1, 1, 5));
        Tween &walk = createTween().setLoops();
        walk.tweenProperty(*speaker, "position", Vector3{2, 0, -2}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        walk.tweenProperty(*speaker, "position", Vector3{-2, 0, -4}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        Tween &grow = createTween().setLoops();
        grow.tweenProperty(*bubble, "size", Vector2{96, 40}, 50);
        grow.tweenProperty(*bubble, "size", Vector2{32, 24}, 50);
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("replay_line"))
            line->setText(line->text()); // the same text again: its reveal starts again
        speaker->rotation.y = (speaker->rotation.y + 200) & 0x7FFF;
    }
};
