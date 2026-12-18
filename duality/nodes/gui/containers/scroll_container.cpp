#include "duality/nodes/gui/containers/scroll_container.h"

#include "duality/core/input/gestures.h"
#include "duality/nodes/gui/containers/container.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(ScrollContainer,
        DL_FIELD(horizontal),
        DL_FIELD(scroll),
        DL_FIELD(followFocus),
        DL_FIELD(smoothScroll),
        DL_FIELD(pageSnap));

namespace {

// A flick slows by 1/16 a frame and stops below a quarter pixel a frame: one at 240 px/s
// (4 px a frame, the slowest flick) runs about 64 px.
constexpr fx12 FLICK_FRICTION = fx12(15) / 16;
constexpr fx12 FLICK_STOP = fx12(1) / 4;
constexpr int FRAMES_PER_SECOND = 60;

} // namespace

Control *ScrollContainer::content()
{
    for (Node &child : children())
        if (Control *c = child.as<Control>())
            return c;
    return nullptr;
}

fx12 ScrollContainer::clamped(fx12 pixels) const
{
    return pixels < 0 ? fx12(0) : pixels > maxScroll_ ? maxScroll_ : pixels;
}

InheritedState ScrollContainer::propagate(InheritedState fromParent)
{
    InheritedState mine = Control::propagate(fromParent);
    Control *list = content();
    if (!list)
        return mine;
    if (Container *c = list->as<Container>())
        c->sortIfPending(); // the items' places, before measuring them

    // The items' extent along the axis, in the content's space.
    fx12 first = 0, last = 0;
    bool any = false;
    for (const Node &child : list->children())
        if (const Control *item = child.as<Control>(); item && item->visible)
        {
            const fx12 start = along(item->position) - along(item->size) / 2;
            const fx12 end = start + along(item->size);
            if (!any || start < first)
                first = start;
            if (!any || end > last)
                last = end;
            any = true;
        }

    const fx12 length = boxLength();
    const fx12 extent = last - first;
    if (pageSnap && length > 0)
    {
        pageCount_ = 1;
        while (fx12(pageCount_) * length < extent && pageCount_ < 1000)
            pageCount_++;
        maxScroll_ = fx12(pageCount_ - 1) * length;
    }
    else
    {
        maxScroll_ = extent > length ? extent - length : fx12(0);
        pageCount_ = 1;
        for (fx12 covered = length; length > 0 && covered < extent && pageCount_ < 1000; covered += length)
            pageCount_++;
    }
    scroll = clamped(scroll);

    // The list's start at the box's start, moved back by the scroll in whole pixels (a sprite and
    // a label then move together).
    const fx12 at = -length / 2 - first - fx12(scroll.toInt());
    (horizontal ? list->position.x : list->position.y) = at;

    clip_.topLeft = globalPosition() - size / 2;
    clip_.bottomRight = clip_.topLeft + size;
    clip_.content = list;
    mine.clip = &clip_;
    return mine;
}

void ScrollContainer::scrollTo(fx12 pixels)
{
    pixels = clamped(pixels);
    velocity_ = 0;
    if (smoothScroll && isInsideTree() && !tree()->editorMode())
    {
        glideTarget_ = pixels;
        gliding_ = pixels != scroll;
    }
    else
    {
        scroll = pixels;
        gliding_ = false;
    }
}

void ScrollContainer::ensureVisible(const Control &item)
{
    const fx12 length = boxLength();
    const fx12 viewStart = along(globalPosition()) - length / 2;
    const fx12 start = along(item.globalPosition()) - along(item.size) / 2;
    const fx12 end = start + along(item.size);
    // The item's place on screen is from the current scroll, so the targets are measured from it.
    if (pageSnap && length > 0)
        scrollToPage(((start - viewStart + scroll) / length).toInt()); // its offset in the list
    else if (start < viewStart)
        scrollTo(scroll - (viewStart - start));
    else if (end > viewStart + length)
        scrollTo(scroll + (end - viewStart - length));
}

int ScrollContainer::page() const
{
    const fx12 length = boxLength();
    if (length <= 0)
        return 0;
    return ((scroll + length / 2) / length).toInt();
}

void ScrollContainer::scrollToPage(int index)
{
    if (index < 0)
        index = 0;
    if (index > pageCount_ - 1)
        index = pageCount_ - 1;
    scrollTo(fx12(index) * boxLength());
}

void ScrollContainer::engineProcess()
{
    if (dragging_)
        return;
    if (velocity_ != 0)
    {
        scroll = clamped(scroll + velocity_);
        velocity_ = velocity_ * FLICK_FRICTION;
        if (abs(velocity_) < FLICK_STOP || scroll == 0 || scroll == maxScroll_)
            velocity_ = 0;
    }
    else if (gliding_)
    {
        // A quarter of the way each frame, at least a pixel: fast at first, then settling.
        const fx12 left = glideTarget_ - scroll;
        fx12 step = left / 4;
        if (abs(step) < 1)
            step = abs(left) < 1 ? left : left < 0 ? fx12(-1) : fx12(1);
        scroll += step;
        if (scroll == glideTarget_)
            gliding_ = false;
    }
}

void ScrollContainer::engineGesture(const input::Gestures &g)
{
    const int delta = horizontal ? g.deltaX : g.deltaY;
    if (g.dragging)
    {
        dragging_ = true;
        gliding_ = false;
        velocity_ = 0;
        scroll = clamped(scroll - fx12(delta)); // the list follows the stylus
    }
    if (!g.dragEnded)
        return;
    dragging_ = false;
    const fx12 speed = g.flick ? -along(g.flickVelocity) / FRAMES_PER_SECOND : fx12(0);
    if (pageSnap && boxLength() > 0)
    {
        // A flick turns to the next page in its direction; otherwise the nearest page.
        const fx12 at = scroll / boxLength(); // in pages; toInt() rounds down
        int target = page();
        if (speed > 0)
            target = at.toInt() + 1;
        else if (speed < 0)
            target = -(-at).toInt() - 1; // rounded up, less one
        scrollToPage(target);
    }
    else
        velocity_ = speed;
}

void ScrollContainer::engineDescendantFocused(Control &focused, bool /*byNavigation*/)
{
    const Control *list = content();
    if (!followFocus || !list)
        return;
    // The item: the focused control's ancestor (or itself) that is a child of the content.
    const Node *item = &focused;
    while (item && item->parent() != list)
        item = item->parent();
    if (const Control *c = item ? item->as<Control>() : nullptr)
        ensureVisible(*c);
}

bool ScrollContainer::engineTakesDrag(const input::Gestures &g) const
{
    if (maxScroll_ <= 0)
        return false; // nothing to scroll: the item keeps its drag
    const int a = horizontal ? g.offsetX() : g.offsetY(), b = horizontal ? g.offsetY() : g.offsetX();
    return (a < 0 ? -a : a) >= (b < 0 ? -b : b); // mostly along the axis
}
