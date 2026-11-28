#include "duality/nodes/2d/echo_effect.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/screen_effects.h"

#include <algorithm>

DL_TYPE(EchoEffect, DL_FIELD(strength));

// Every frame, so a scene change (which resets the screen effects) or `visible` takes effect.
void EchoEffect::engineProcess()
{
    DL_ASSERT(!tree()->singleScreen() || tree()->engine() == Engine::Main,
              "'%s': only the main engine can echo; this scene draws with the sub engine (swap the screens)", name());
    screen::setEcho(Engine::Main, isVisibleInTree() ? std::clamp(strength, 1, 15) : 0);
}

void EchoEffect::engineExitTree()
{
    screen::setEcho(Engine::Main, 0);
    Node2D::engineExitTree();
}
