#include "duality/nodes/3d/camera3d.h"

#include "duality/nodes/3d/sub_viewport.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(Camera3D,
        DL_FIELD(projection),
        DL_ANGLE(fov),
        DL_FIELD(size),
        DL_FIELD(zNear),
        DL_FIELD(zFar),
        DL_ACCESSOR(current, isCurrent, setCurrent));

namespace {

constexpr fx12 DS_ASPECT = fx12(4) / 3; // 256 x 192

// Every Camera3D under `node`, in tree order, until `visit` returns false; not those under a
// SubViewport (its own point of view). (NodeType: Node or const Node, giving Camera3D & or const Camera3D &.)
template <class NodeType, class Visit>
bool forEachCamera(NodeType &node, Visit &&visit)
{
    if (auto *camera = node.template as<Camera3D>())
        if (!visit(*camera))
            return false;
    for (Node &child : node.children())
        if (!child.template as<SubViewport>() && !forEachCamera(child, visit))
            return false;
    return true;
}

} // namespace

void Camera3D::setCurrent(bool current)
{
    current_ = current;
    if (current && isInsideTree())
        clearOthers();
}

void Camera3D::engineEnterTree()
{
    if (current_)
        clearOthers();
}

void Camera3D::clearOthers()
{
    Node *root = tree()->root();
    if (!root)
        return;
    forEachCamera(*root, [this](Camera3D &camera) {
        if (&camera != this && camera.isInsideTree()) // (one still entering clears this one in turn)
            camera.current_ = false;
        return true;
    });
}

Projection Camera3D::cameraProjection() const { return cameraProjection(DS_ASPECT); }

Projection Camera3D::cameraProjection(fx12 aspect) const
{
    if (projection == CameraProjection::Orthogonal)
        return Projection::createOrthogonalAspect(size, aspect, zNear, zFar);
    return Projection::createPerspective(fov, aspect, zNear, zFar);
}

// The screen's 192 rows span 2 d tan(fov / 2) metres at distance d (Projection::createPerspective's height).
fx12 Camera3D::pixelSizeAt(fx12 distance) const
{
    if (projection == CameraProjection::Orthogonal)
        return size / 192;
    const int half = fov / 2;
    return distance * 2 * sinFx(half) / cosFx(half) / 192;
}

Vector3 Camera3D::projectRayOrigin(Vector2 screenPoint) const
{
    const Transform3D t = globalTransform();
    if (projection != CameraProjection::Orthogonal)
        return t.origin;
    const Vector2 ndc = renderer_3d::screenToNdc(screenPoint);
    return t * cameraProjection().pointAtDepth(ndc.x, ndc.y, zNear);
}

Vector3 Camera3D::projectRayNormal(Vector2 screenPoint) const
{
    const Basis basis = globalTransform().basis.orthonormalized(); // (a scaled camera doesn't bend the ray)
    if (projection == CameraProjection::Orthogonal)
        return basis * Vector3{0, 0, -1};
    const Vector2 ndc = renderer_3d::screenToNdc(screenPoint);
    return (basis * cameraProjection().pointAtDepth(ndc.x, ndc.y, 1)).normalized();
}

Vector2 Camera3D::unprojectPosition(Vector3 globalPoint) const
{
    const Vector3 local = globalTransform().affineInverse() * globalPoint;
    if (local.z >= 0 && projection != CameraProjection::Orthogonal)
        return {-10000, -10000}; // no place on the screen (isPositionBehind); far off it, not a panic
    const Vector3 ndc = cameraProjection().projectPoint(local);
    return {(ndc.x + 1) * 128, (1 - ndc.y) * 96};
}

bool Camera3D::isPositionBehind(Vector3 globalPoint) const
{
    return (globalTransform().affineInverse() * globalPoint).z >= 0;
}

MeshInstance3D *Camera3D::pickMesh(Vector2 screenPoint, int layers) const
{
    Node *root = isInsideTree() ? tree()->root() : nullptr;
    if (!root)
        return nullptr;
    renderer_3d::ViewPoint view;
    view.transform = globalTransform();
    view.projection = cameraProjection();
    view.orthographic = projection == CameraProjection::Orthogonal;
    view.zNear = zNear;
    view.zFar = zFar;
    return renderer_3d::pick(*root, view, screenPoint, layers);
}

const Camera3D *Camera3D::currentIn(const Node &root)
{
    const Camera3D *first = nullptr, *marked = nullptr;
    forEachCamera(root, [&](const Camera3D &camera) {
        if (!first)
            first = &camera;
        if (camera.current_)
            marked = &camera;
        return !marked;
    });
    return marked ? marked : first;
}
