// The picking scene's camera (scenes/pick.scene.json, 3D-17): a tap on the touch screen picks the mesh
// under the stylus (Camera3D::pickMesh) and gives it the highlight material; a second tap on it takes the
// highlight off. The scene is a one-screen scene that moves itself to the bottom screen as it starts, so
// the 3D picture is under the stylus.

#pragma once

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstdio>

/// A camera that picks the mesh tapped on the touch screen and highlights it.
class TouchPicker : public Camera3D
{
    DL_NODE(TouchPicker, Camera3D)

public:
    /// The material a picked mesh is shown with (none: picked meshes don't change).
    StandardMaterial3D *highlight = nullptr;
    /// The Label that says what was picked (none: nothing is said).
    NodeRef<Label> report;
    /// The scene Start goes to.
    const char *nextScene = "cube";

    void ready() override
    {
        if (app::stage().screenOf(*tree()) == Screen::Top)
            app::stage().moveScene(Screen::Top, Screen::Bottom); // 3D is on the main engine: put it under the stylus
    }

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene(nextScene);
        const input::Touch &t = input::touch();
        if (!t.pressed)
            return;
        MeshInstance3D *hit = pickMesh(Vector2{t.x, t.y});
        if (hit && highlight)
            hit->materialOverride = hit->materialOverride == highlight ? nullptr : highlight;
        if (report)
        {
            char line[64];
            std::snprintf(line, sizeof line, "Picked: %s", hit ? hit->name() : "nothing");
            report->setText(line);
        }
    }
};
