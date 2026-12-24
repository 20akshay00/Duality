#include "duality/nodes/2d/text/world_label2d.h"

DL_TYPE(WorldLabel2D,
        DL_FIELD(screens));

const Texture *WorldLabel2D::updatePicture() const
{
    label_text::TextBox box = textBox(); // looks the text up again after a language change
    box.ink = color();                   // untinted: the sprite's palette is tinted by the renderer
    box.edge = outlineColor();
    const bool changed = strip.changed;
    strip.changed = false;
    return picture_.update(box, changed, screens);
}

void WorldLabel2D::engineExitTree()
{
    picture_.release();
    Label::engineExitTree();
}
