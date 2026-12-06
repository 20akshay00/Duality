// SpriteTexture: a sprite-sized texture shown by a node that draws itself but isn't a
// Sprite2D (TextureButton, TextureProgressBar). Like a Sprite2D's, it is uploaded to the VRAM
// of its screens while the node is in the tree: the node calls acquire() on entering and
// release() on leaving, and passes whether it is in the tree when the texture or the screens
// change.

#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"

class SpriteTexture
{
public:
    explicit SpriteTexture(Screens screens) : screens_(screens) {}
    ~SpriteTexture() { release(); }
    SpriteTexture(const SpriteTexture &) = delete; // reference counts must not be duplicated
    SpriteTexture &operator=(const SpriteTexture &) = delete;

    Texture *texture() const { return texture_; }
    Screens screens() const { return screens_; }
    // `owner`: the node's name, for the message if the texture is too large for a sprite.
    void setTexture(Texture *texture, bool inTree, const char *owner);
    void setScreens(Screens screens, bool inTree, const char *owner);

    void acquire(const char *owner);
    void release();

private:
    Texture *texture_ = nullptr;
    Screens screens_;
    bool acquired_ = false; // holding references on texture_ for screens_
};
