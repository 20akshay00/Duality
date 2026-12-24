#include "duality/nodes/servers/gui_input.h"

#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/platform/display_state.h"

#include <cstdint>

namespace {

// A paused control takes nothing (pausing.h; asked last, as it walks up the tree).
bool takesTouch(const Control &c, Vector2 at)
{
    return c.isVisibleInTree() && c.hasPoint(at) && pausing::takesInput(c);
}

// Scrolled out of a ScrollContainer's box still counts: focusing it scrolls it back.
bool navigable(const Control &c) { return c.focusMode == FocusMode::All && c.isVisibleBeforeClipping() && pausing::takesInput(c); }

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

bool isInside(const Node &n, const Node &ancestor)
{
    for (const Node *p = &n; p; p = p->parent())
        if (p == &ancestor)
            return true;
    return false;
}

// What a scope focuses on opening: its first control with autofocus that can take the focus,
// else its first that the d-pad can reach.
Control *firstFocusIn(Control &scope)
{
    Control *autofocused = nullptr, *first = nullptr;
    forEachControl(scope, [&](Control &c) {
        if (&c == &scope || c.focusMode == FocusMode::None || !c.isVisibleBeforeClipping())
            return;
        if (c.autofocus && !autofocused)
            autofocused = &c;
        if (c.focusMode == FocusMode::All && !first)
            first = &c;
    });
    return autofocused ? autofocused : first;
}

} // namespace

Control *GuiInput::controlAt(Node &root, Vector2 world)
{
    Control *hit = nullptr;
    forEachControl(root, [&](Control &c) {
        if (takesTouch(c, world))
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
        previousFocus_ = old;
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
    if (previousFocus_ == &control)
        previousFocus_ = nullptr;
    if (refocus_ == &control)
        refocus_ = nullptr;
    for (int i = 0; i < changeCount_;)
        if (changes_[i].scope == &control)
        {
            for (int j = i + 1; j < changeCount_; j++)
                changes_[j - 1] = changes_[j];
            changeCount_--;
        }
        else
            i++;
    for (int i = 0; i < scopeCount_; i++)
        if (scopes_[i].opener == &control)
            scopes_[i].opener = nullptr;
    // A scope freed while open: its controls left first and took the focus with them, so the
    // opener gets it back at the next update (no signals from inside exitTree).
    for (int i = 0; i < scopeCount_; i++)
        if (scopes_[i].scope == &control)
        {
            if (i == scopeCount_ - 1 && !focus_)
                refocus_ = scopes_[i].opener;
            for (int j = i + 1; j < scopeCount_; j++)
                scopes_[j - 1] = scopes_[j];
            scopeCount_--;
            break;
        }
}

void GuiInput::scopeShownChanged(Control &scope, bool shown)
{
    DL_ASSERT(changeCount_ < MAX_SCOPES * 2, "GUI: more than %d focus scopes shown or hidden in one frame",
              MAX_SCOPES * 2);
    changes_[changeCount_++] = {&scope, shown};
}

void GuiInput::applyScopeChanges()
{
    const int count = changeCount_;
    changeCount_ = 0;
    // Hides from the top of the stack down, so each finds the focus where the one above left it
    // (scopes opened over each other need not be nested in the tree); then shows in tree order.
    for (int s = scopeCount_ - 1; s >= 0; s--)
        for (int i = 0; i < count; i++)
            if (!changes_[i].shown && s < scopeCount_ && changes_[i].scope == scopes_[s].scope)
            {
                closeScope(*changes_[i].scope);
                break;
            }
    for (int i = 0; i < count; i++)
        if (changes_[i].shown)
            openScope(*changes_[i].scope);
}

// A paused scope (a command window under the pause menu) keeps its place but bounds nothing: the menu
// may be a plain group of controls outside it.
Control *GuiInput::topScope() const
{
    for (int i = scopeCount_ - 1; i >= 0; i--)
        if (pausing::takesInput(*scopes_[i].scope))
            return scopes_[i].scope;
    return nullptr;
}

bool GuiInput::insideTopScope(const Control &c) const
{
    const Control *top = topScope();
    return !top || isInside(c, *top);
}

void GuiInput::openScope(Control &scope)
{
    for (int i = 0; i < scopeCount_; i++)
        if (scopes_[i].scope == &scope)
            return;
    if (scopeCount_ == MAX_SCOPES)
        DL_PANIC("GUI: more than %d focus scopes open at once ('%s')", MAX_SCOPES, scope.name());
    // Code that focused a control inside before it opened (grabFocus in the same frame as
    // show()) chose the first focus; the opener is then the control before it.
    const bool focusedInside = focus_ && isInside(*focus_, scope);
    Control *opener = focusedInside ? previousFocus_ : focus_;
    if (opener && isInside(*opener, scope))
        opener = nullptr;
    scopes_[scopeCount_++] = {&scope, opener};
    if (!focusedInside)
        setFocus(firstFocusIn(scope));
}

void GuiInput::closeScope(Control &scope)
{
    int i = 0;
    while (i < scopeCount_ && scopes_[i].scope != &scope)
        i++;
    if (i == scopeCount_)
        return;
    const bool wasTop = i == scopeCount_ - 1;
    Control *opener = scopes_[i].opener;
    for (int j = i + 1; j < scopeCount_; j++)
        scopes_[j - 1] = scopes_[j];
    scopeCount_--;
    // Back to the opener, if the focus was inside (or nowhere) and the opener can take it; else
    // nowhere, and the scope below (closing in the same frame) gives the focus to its own opener.
    if (wasTop && focus_ && !isInside(*focus_, scope))
        return;
    if (wasTop)
        setFocus(opener && opener->isVisibleBeforeClipping() ? opener : nullptr, true);
}

void GuiInput::update(Node *root, const ScreenLayout &layout, std::optional<Engine> touched)
{
    applyScopeChanges();
    if (refocus_)
    {
        Control *c = refocus_;
        refocus_ = nullptr;
        if (!focus_ && c->isVisibleBeforeClipping())
            setFocus(c, true);
    }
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
    if (touched_ && !pausing::takesInput(*touched_)) // paused under the stylus: let go outside its box
    {
        Control *c = touched_;
        touched_ = nullptr;
        c->engineTouchReleased(at, false);
    }
    if (!touched)
        touched_ = nullptr;
    else if (touch.pressed)
    {
        // Under an open scope, taps outside it reach nothing.
        Control *top = topScope();
        touched_ = controlAt(top ? *top : *root, at);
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

    // A control that was focused when the game paused keeps the focus for afterwards but hears nothing; the
    // d-pad still moves on from it, to the menu's controls.
    const bool focusListens = focus_ && pausing::takesInput(*focus_);

    // ui_cancel goes to the top scope, in the tree holding the focus (or this one if neither has it).
    if (Control *top = topScope(); top && input::pressed("ui_cancel") && (focus_ || !peer_ || !peer_->focus_) &&
                                   !(focusListens && focus_->engineUsesCancel()))
    {
        top->cancelled.emit();
        if (top->closeOnCancel && topScope() == top) // a handler may have closed it
        {
            top->visible = false;
            top->scopeShown_ = false; // closed now, so propagate has nothing to report
            closeScope(*top);
        }
        return;
    }

    if (!focus_)
        return;
    if (focusListens && input::pressed("ui_accept"))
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
            if (focusListens && focus_->engineNavigate(m.direction))
                break;
            Control *next = focus_->focusNeighbour(m.direction);
            if (!next || !navigable(*next) || !insideTopScope(*next))
            {
                Control *top = topScope();
                next = neighbour(top ? *top : *root, *focus_, m.direction);
            }
            if (next)
                setFocus(next, true);
            break;
        }
}
