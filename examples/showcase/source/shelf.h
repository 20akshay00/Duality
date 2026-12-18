// Shelf (scenes/shelf.scene.json, the bottom screen; not in the hub: `run pc shelf`, `build
// START_SCENE=shelf`): a list and a paged grid in ScrollContainers (F3). The d-pad moves the focus,
// also onto items scrolled out of view; A or a tap presses; a drag or flick scrolls. The bottom line
// names the last item pressed and the grid's page.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/containers/scroll_container.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

/// The shelf: reports presses and the grid's page; counts presses for replays (--print Shelf:presses).
class Shelf : public Node2D
{
    DL_NODE(Shelf, Node2D)

public:
    /// The list's ScrollContainer.
    NodeRef<ScrollContainer> list;
    /// The grid's ScrollContainer (page snap).
    NodeRef<ScrollContainer> grid;
    /// The line naming the last item pressed and the grid's page.
    NodeRef<Label> report;

    /// How many items were pressed.
    int presses = 0;

    void ready() override
    {
        setLook(rgb15(4, 3, 8));
        for (ScrollContainer *s : {list.get(), grid.get()})
            for (Node &content : s->children()) // the VBoxContainer or GridContainer
                for (Node &item : content.children())
                    if (Button *b = item.as<Button>())
                        b->pressed.connect<&Shelf::onPressed>(this);
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        report->format("%s  page %d/%d", pressedName_, grid->page() + 1, grid->pageCount());
    }

private:
    void onPressed()
    {
        presses++;
        // The control pressed has the focus: a tap focuses it, A presses the focused one.
        if (const Control *c = tree()->gui().focus())
            if (const Label *name = c->getNode<Label>("Name"))
                pressedName_ = name->text();
    }

    const char *pressedName_ = "";
};
