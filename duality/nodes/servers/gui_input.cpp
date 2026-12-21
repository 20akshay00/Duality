#include "duality/nodes/servers/gui_input.h"

#include "duality/core/input/input.h"
#include "duality/nodes/gui/control.h"
#include "duality/platform/display_state.h"

#include <cstdint>

namespace {

bool takesTouches(const Control &c) { return c.isVisibleInTree(); }

// Scrolled out of a ScrollContainer's box still counts: focusing it scrolls it back.
bool navigable(const Control &c) { return c.focusMode == FocusMode::All && c.isVisibleBeforeClipping(); }

} // namespace

// A drag began on `on`: the nearest container above it that takes it over (a ScrollContainer),
// unless `on` uses drags itself (a slider).
Control *GuiInput::dragTaker(Control &on, const input::Gestures &g)
{
    if (on.engineUsesDrag())
        return nullptr;
    for (Node *p = on.parent(); p; p = p->parent())
        if (Control *c = p->as<Control>(); c && c->engineTakesDrag(g))
            return c;
    return nullptr;
}

namespace {

// Pre-order walk (parents before children, children in order): the order nodes are drawn.
template <class F>
void forEachControl(Node &node, F &&f)
{
    if (Control *c = node.as<Control>())
        f(*c);
    for (Node &child : node.children())
        forEachControl(child, f);
}

int64_t absRaw(fx12 v) { return v.raw() < 0 ? -int64_t(v.raw()) : int64_t(v.raw()); }

} // namespace

Control *GuiInput::controlAt(Node &root, Vector2 world)
{
    Control *hit = nullptr;
    forEachControl(root, [&](Control &c) {
        if (takesTouches(c) && c.hasPoint(world))
            hit = &c; // a later one is drawn over it
    });
    return hit;
}

Control *GuiInput::neighbour(Node &root, const Control &from, Vector2 direction)
{
    const Vector2 f = from.centre();
    Control *best = nullptr;
    int64_t bestScore = 0;
    forEachControl(root, [&](Control &c) {
        if (&c == &from || !navigable(c))
            return;
        const Vector2 d = c.centre() - f;
        // Along the direction and across it (the direction is a unit step on one axis).
        const fx12 ahead = direction.x != 0 ? d.x * direction.x : d.y * direction.y;
        const fx12 sideways = direction.x != 0 ? d.y : d.x;
        if (ahead <= 0)
            return;
        const int64_t score = int64_t(ahead.raw()) + 2 * absRaw(sideways);
        if (!best || score < bestScore)
        {
            best = &c;
            bestScore = score;
        }
    });
    return best;
}

void GuiInput::setFocus(Control *control, bool byNavigation)
{
    if (control == focus_)
        return;
    if (control && peer_ && peer_->focus_)
        peer_->setFocus(nullptr); // one focus across both screens' trees
    Control *old = focus_;
    focus_ = control;
    if (old)
        old->setFocused(false, byNavigation);
    // A focusExited handler may have moved the focus elsewhere: then that stands.
    if (control && focus_ == control)
        control->setFocused(true, byNavigation);
}

void GuiInput::autofocus(Control &control)
{
    if (!autofocus_)
        autofocus_ = &control;
}

void GuiInput::remove(Control &control)
{
    if (focus_ == &control)
        focus_ = nullptr;
    if (touched_ == &control)
        touched_ = nullptr;
    if (autofocus_ == &control)
        autofocus_ = nullptr;
}

void GuiInput::update(Node *root, const ScreenLayout &layout, std::optional<Engine> touched)
{
    if (autofocus_)
    {
        Control *c = autofocus_;
        autofocus_ = nullptr;
        if (!focus_ && c->isVisibleBeforeClipping())
            setFocus(c);
    }
    if (focus_ && !focus_->isVisibleBeforeClipping())
        setFocus(nullptr);
    if (!root)
        return;
    if (input::muted()) // a transition's "out": a touch that began before it is forgotten
    {
        touched_ = nullptr;
        return;
    }

    // The stylus is on the bottom screen: the `touched` engine's half of this tree's world.
    const input::Touch &touch = input::touch();
    const Vector2 at{touch.x, layout.worldTop[int(touched.value_or(Engine::Sub))] + touch.y};
    if (!touched)
        touched_ = nullptr;
    else if (touch.pressed)
    {
        touched_ = controlAt(*root, at);
        if (Control *c = touched_)
        {
            if (c->focusMode != FocusMode::None)
                setFocus(c);
            c->engineTouchPressed(at);
            c->touched.emit();
        }
    }
    else
    {
        // Gestures go to the control the touch began on, wherever the stylus is now; before the
        // release below lets go of it, so a tap arrives ahead of a Button's press. A handler that
        // frees the control clears touched_ (remove()).
        const input::Gestures &g = input::gestures();
        if (touched_ && g.dragStarted)
            if (Control *taker = dragTaker(*touched_, g))
            {
                // The container scrolls instead: the control under the stylus is let go
                // outside its box, so a Button isn't pressed.
                Control *c = touched_;
                touched_ = taker;
                c->engineTouchReleased(at, false);
            }
        if (touched_ && g.any())
        {
            Control *c = touched_;
            c->engineGesture(g);
            if (touched_ == c) // still there
                c->guiInput.emit(g);
        }
        if (touch.released && touched_)
        {
            Control *c = touched_;
            touched_ = nullptr;
            c->engineTouchReleased(at, c->isVisibleInTree() && c->hasPoint(at));
        }
        else if (touch.held && touched_)
            touched_->engineTouchHeld(at); // a drag (a slider's grabber)
    }

    if (!focus_)
        return;
    if (input::pressed("ui_accept"))
    {
        focus_->engineAccept();
        if (!focus_)
            return;
    }
    static constexpr struct
    {
        input::Action action;
        Vector2 direction;
    } MOVES[] = {
        {"ui_up", {0, -1}},
        {"ui_down", {0, 1}},
        {"ui_left", {-1, 0}},
        {"ui_right", {1, 0}},
    };
    for (const auto &m : MOVES)
        if (input::pressed(m.action))
        {
            if (focus_->engineNavigate(m.direction))
                break;
            Control *next = focus_->focusNeighbour(m.direction);
            if (!next || !navigable(*next))
                next = neighbour(*root, *focus_, m.direction);
            if (next)
                setFocus(next, true);
            break;
        }
}
