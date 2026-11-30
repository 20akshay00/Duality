#include "duality/nodes/3d/camera3d.h"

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

// Every Camera3D under `node`, in tree order, until `visit` returns false. (NodeType: Node or
// const Node, giving Camera3D & or const Camera3D &.)
template <class NodeType, class Visit>
bool forEachCamera(NodeType &node, Visit &&visit)
{
    if (auto *camera = node.template as<Camera3D>())
        if (!visit(*camera))
            return false;
    for (Node &child : node.children())
        if (!forEachCamera(child, visit))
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

Projection Camera3D::cameraProjection() const
{
    if (projection == CameraProjection::Orthogonal)
        return Projection::createOrthogonalAspect(size, DS_ASPECT, zNear, zFar);
    return Projection::createPerspective(fov, DS_ASPECT, zNear, zFar);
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
