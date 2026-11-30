#include "duality/nodes/tree/renderer_3d.h"

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/platform/geometry_list.h"

namespace renderer_3d {

namespace {

// The default light (until 3D-9): where its light travels, in camera space: from the upper left,
// in front of the camera, towards the lower right, away from it.
constexpr Vector3 DEFAULT_LIGHT{fx12::fromRaw(2090), fx12::fromRaw(-2499), fx12::fromRaw(-2499)}; // (0.51, -0.61, -0.61)
constexpr uint16_t DEFAULT_DIFFUSE = rgb15(31, 31, 31);
constexpr uint16_t DEFAULT_AMBIENT = rgb15(8, 8, 8);

void addMeshes(const Node &node, const CameraView &view, GeometryList &list)
{
    if (const MeshInstance3D *instance = node.as<MeshInstance3D>())
    {
        if (!instance->isVisibleInTree())
            return; // hidden: its subtree too
        MeshMatrix matrix;
        if (const Mesh *mesh = instance->mesh;
            mesh && meshMatrix(view, instance->globalTransform(), mesh->scaleShift, matrix))
        {
            list.matrixLoad(matrix.loaded.toGx());
            list.matrixScale(matrix.scale);
            list.appendPacked(mesh->words, mesh->wordCount, mesh->polygons, mesh->vertices);
        }
    }
    for (const Node &child : node.children())
        addMeshes(child, view, list);
}

} // namespace

bool splitRotationScale(const Basis &basis, Basis &rotation, Vector3 &scale)
{
    scale = {basis.x.length(), basis.y.length(), basis.z.length()};
    if (scale.x == 0 || scale.y == 0 || scale.z == 0)
        return false;
    rotation = {basis.x / scale.x, basis.y / scale.y, basis.z / scale.z};
    return true;
}

CameraView cameraView(const Transform3D &camera)
{
    Basis rotation;
    Vector3 scale;
    if (!splitRotationScale(camera.basis, rotation, scale))
        rotation = Basis{}; // a camera scaled to nothing: looks straight ahead
    return {rotation.transposed(), camera.origin};
}

bool meshMatrix(const CameraView &view, const Transform3D &mesh, int scaleShift, MeshMatrix &out)
{
    Basis rotation;
    if (!splitRotationScale(mesh.basis, rotation, out.scale))
        return false;
    out.loaded = {view.inverseRotation * rotation, view.inverseRotation * (mesh.origin - view.origin)};
    out.scale *= 1 << scaleShift;
    return true;
}

void build(const Node &root, GeometryList &list)
{
    const Camera3D *camera = Camera3D::currentIn(root);
    if (!camera)
        return;
    list.viewport(0, 0, 255, 191);
    list.matrixMode(GxMatrixMode::Projection);
    list.matrixLoad(camera->cameraProjection().toGx());
    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixIdentity(); // the light below is turned by the identity: it stays fixed to the camera
    list.lightVector(0, DEFAULT_LIGHT);
    list.lightColor(0, rgb15(31, 31, 31));
    list.diffuseAmbient(DEFAULT_DIFFUSE, DEFAULT_AMBIENT);
    list.specularEmission(0, 0);
    GxPolygonAttributes attributes;
    attributes.lights = 1;
    list.polygonAttributes(attributes);
    list.textureImage(0);
    addMeshes(root, cameraView(camera->globalTransform()), list);
}

} // namespace renderer_3d
