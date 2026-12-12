#include "duality/nodes/3d/sprites/sprite3d.h"

DL_TYPE(Sprite3D,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_FIELD(frame),
        DL_FIELD(billboard),
        DL_FIELD(pixelSize),
        DL_FIELD(offset),
        DL_FIELD(flipH),
        DL_FIELD(flipV),
        DL_FIELD(modulate),
        DL_FIELD(polygonId),
        DL_FIELD(fog));

void Sprite3D::setTexture(Texture *texture)
{
    if (texture == texture_)
        return;
    const bool held = acquired_;
    releaseTexture();
    texture_ = texture;
    if (held)
        acquireTexture();
}

void Sprite3D::acquireTexture()
{
    if (acquired_ || !texture_)
        return;
    texture_->acquireQuad();
    acquired_ = true;
}

void Sprite3D::releaseTexture()
{
    if (!acquired_)
        return;
    texture_->releaseQuad();
    acquired_ = false;
}

BillboardAxes Sprite3D::uprightAxes(const Basis &inverseRotation)
{
    // The camera's right in the world is the first row of its inverted rotation. Flattened onto the
    // ground and made length 1, then taken into the view; up is the world's up in the view.
    const Basis &r = inverseRotation;
    const Vector3 flat{r.x.x, 0, r.z.x};
    const fx12 length = flat.length();
    if (length < fx12(1) / 16)
        return BillboardAxes{}; // the camera rolled on its side: no ground direction to keep, face it
    const Vector3 h = flat / length;
    return BillboardAxes{r.x * h.x + r.z * h.z, r.y};
}

BillboardAxes Sprite3D::axesInView(const Basis &inverseRotation, const BillboardAxes &upright) const
{
    const Basis &g = globalTransform().basis;
    if (billboard == SpriteBillboard::Fixed)
        return BillboardAxes{inverseRotation * g.x, inverseRotation * g.y};
    const BillboardAxes unit = billboard == SpriteBillboard::Upright ? upright : BillboardAxes{};
    return BillboardAxes{unit.across * g.x.length(), unit.upward * g.y.length()};
}

// The node's +x (the art's right) seen from the camera: its x in the view is its part along the camera's
// right. Exactly side-on to it (walking straight at the camera or away) counts as right.
bool Sprite3D::facesCameraLeft(const Basis &inverseRotation) const
{
    if (billboard == SpriteBillboard::Fixed)
        return false; // drawn in the node's own plane: its back already shows the art mirrored
    return (inverseRotation * globalTransform().basis.x).x < 0;
}

bool Sprite3D::worldSprite(const Basis &inverseRotation, Vector3 cameraOrigin, const BillboardAxes &upright,
                           WorldSprite &out) const
{
    if (!texture_ || modulate.alpha == 0)
        return false;
    const Texture &t = *texture_;
    const Texture3DData *stored = t.texture3D();
    out.width = uint16_t(stored ? stored->artWidth : t.width());
    out.height = uint16_t(stored ? stored->artHeight : t.height());
    if (t.quadReady())
    {
        out.image = t.quadImage(frame >= 0 && frame < t.frameCount() ? frame : 0);
        out.palette = t.quadPalette();
    }
    else
        out.image = 0; // no 3D texture memory: a square in the tint's colour

    out.pivot = inverseRotation * (globalPosition() - cameraOrigin);
    out.axes = axesInView(inverseRotation, upright);
    out.left = (offset.x - fx12(out.width) / 2) * pixelSize;
    out.right = out.left + fx12(out.width) * pixelSize;
    out.bottom = offset.y * pixelSize;
    out.top = out.bottom + fx12(out.height) * pixelSize;
    out.flipH = flipH != facesCameraLeft(inverseRotation);
    out.flipV = flipV;
    out.colour = uint16_t(modulate.value & 0x7FFF);
    out.alpha = uint8_t((modulate.alpha * 31 + 127) / 255);
    out.id = uint8_t(polygonId & 63);
    out.fog = fog;
    return out.alpha > 0;
}
