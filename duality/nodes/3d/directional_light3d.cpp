#include "duality/nodes/3d/directional_light3d.h"

DL_TYPE(DirectionalLight3D,
        DL_FIELD(lightColor),
        DL_FIELD(lightEnergy),
        DL_FIELD(lightCullMask));

uint16_t DirectionalLight3D::hardwareColor() const
{
    const int32_t energy = lightEnergy.raw() < 0 ? 0 : lightEnergy.raw() > 4096 ? 4096 : lightEnergy.raw();
    auto channel = [&](int c) { return int((c * energy + 2048) >> 12); };
    return rgb15(channel(lightColor.red()), channel(lightColor.green()), channel(lightColor.blue()));
}

Vector3 DirectionalLight3D::direction() const
{
    const Vector3 z = globalTransform().basis.z;
    const fx12 length = z.length();
    return length == 0 ? Vector3::FORWARD : -z / length;
}
