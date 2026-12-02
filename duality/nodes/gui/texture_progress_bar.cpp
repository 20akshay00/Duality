#include "duality/nodes/gui/texture_progress_bar.h"

#include <cstdint>

DL_TYPE(TextureProgressBar,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(drawAs));

int TextureProgressBar::shownFrame() const
{
    const Texture *t = texture();
    if (!t || t->frameCount() <= 1)
        return 0;
    // The nearest level: round(ratio * (levels - 1)), in raw integers.
    const int64_t last = t->frameCount() - 1;
    const int frame = int((int64_t(ratio().raw()) * last + 2048) / 4096);
    return frame < 0 ? 0 : (frame > last ? int(last) : frame);
}

void TextureProgressBar::setTexture(Texture *texture)
{
    image_.setTexture(texture, isInsideTree(), name());
    if (texture && size == Vector2{0, 0})
        size = {texture->width(), texture->height()}; // its box (a container's, the editor's): the image
}

void TextureProgressBar::engineEnterTree()
{
    Range::engineEnterTree();
    image_.acquire(name());
}

void TextureProgressBar::engineExitTree()
{
    image_.release();
    Range::engineExitTree();
}
