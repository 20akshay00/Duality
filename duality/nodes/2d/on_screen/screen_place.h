// ScreenPlace: where a 2D node shows: which engine's screen, and where on it. ScreenAnchor2D follows
// its target there, and AudioStreamPlayer2D pans by it.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/platform/display_state.h"

class SceneTree;

struct ScreenPlace
{
    Engine engine = Engine::Main;
    Vector2 pixels; // from the screen's top-left corner; outside 0..256, 0..192 when off the screen
};

// Whether a CanvasLayer is above the node, so that no Camera2D moves it.
bool underCanvasLayer(const Node &node);

// The world point at a screen's top-left: its camera's view, or (0, the screen's top in the layout).
// `canvasLayer`: for what is under a CanvasLayer, where cameras don't apply.
Vector2 screenOrigin(const SceneTree &tree, Engine engine, const ScreenLayout &layout, bool canvasLayer);

// The node's place on the screen it is on: the one whose view holds it, else the one nearer its y.
ScreenPlace screenPlaceOf(const Node2D &node, const SceneTree &tree, const ScreenLayout &layout);
