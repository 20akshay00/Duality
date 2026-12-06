#include "duality/nodes/2d/canvas/sprite2d.h"

#include "duality/core/assert.h"

#include <initializer_list>

// Texture and screens go through their setters, which keep the VRAM reference counts right.
DL_TYPE(Sprite2D,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(frame),
        DL_FIELD(asWindow),
        DL_FIELD(drawAs));

void Sprite2D::setTexture(Texture *texture)
{
    if (texture == texture_)
        return;
    releaseTexture();
    texture_ = texture;
    if (isInsideTree())
        acquireTexture();
}

void Sprite2D::setScreens(Screens screens)
{
    if (screens == screens_)
        return;
    releaseTexture();
    screens_ = screens;
    if (isInsideTree())
        acquireTexture();
}

void Sprite2D::acquireTexture()
{
    if (acquired_ || !texture_)
        return;
    if (!texture_->hasOamForm())
    {
        // Larger than a sprite or 3D only: drawn as a quad on the 3D screen, from its stored 3D form.
        DL_ASSERT(texture_->hasQuadForm(),
                  "'%s': texture '%s' is %dx%d, larger than a sprite; show it with a Background2D, or import it "
                  "with \"use\": \"both\" to draw it as a quad on the 3D screen",
                  name(), texture_->name(), texture_->width(), texture_->height());
        if (includes(screens_, Engine::Main))
            texture_->acquireQuad();
        acquired_ = true;
        return;
    }
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->acquire(screen);
    acquired_ = true;
}

void Sprite2D::releaseTexture()
{
    if (!acquired_)
        return;
    acquired_ = false;
    if (!texture_->hasOamForm())
    {
        if (includes(screens_, Engine::Main))
            texture_->releaseQuad();
        return;
    }
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->release(screen);
    acquired_ = false;
}
