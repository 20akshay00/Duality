// Tests for skeletal animation's data (3D-14, docs/learning/3d.html section 5m): blending two bone poses,
// an animation's frames between samples (looping and not), and a pose's matrix.

#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/bone_pose.h"
#include "tests/check.h"

#include <cstdlib>

namespace {

constexpr int16_t ONE = 4096;
constexpr int16_t HALF_ROOT = 2896; // sqrt(1/2) in 4.12: a quarter turn's quaternion

constexpr BonePose STILL = {{0, 0, 0}, {0, 0, 0, ONE}};
constexpr BonePose TURNED = {{ONE, 0, 0}, {0, 0, HALF_ROOT, HALF_ROOT}}; // a metre along x, a quarter about z

} // namespace

TEST(bone_poses_blend_in_a_straight_line_the_short_way)
{
    CHECK(blendPoses(STILL, TURNED, 0) == STILL);
    CHECK(blendPoses(STILL, TURNED, 1) == TURNED);
    const BonePose half = blendPoses(STILL, TURNED, fx12::fromRaw(2048));
    CHECK(half.position[0] == ONE / 2 && half.rotation[2] == HALF_ROOT / 2);
    // -q is the same turn as q: blending towards it goes the short way, not through a full turn.
    BonePose flipped = TURNED;
    for (int16_t &q : flipped.rotation)
        q = int16_t(-q);
    CHECK(blendPoses(STILL, flipped, fx12::fromRaw(2048)) == half);
}

TEST(bone_pose_matrix_turns_and_moves)
{
    // A quarter turn about z takes +x to +y; then the pose's position is added.
    const Transform3D t = TURNED.transform();
    const Vector3 p = t * Vector3{1, 0, 0};
    CHECK(std::abs(p.x.raw() - ONE) <= 2 && std::abs(p.y.raw() - ONE) <= 2 && p.z == 0);
    const GxMatrix4x3 m = TURNED.gxMatrix();
    CHECK(m.words[9] == ONE && m.words[10] == 0); // the origin is the last row the hardware reads
}

TEST(animation_frames_blend_samples_and_wrap_or_hold)
{
    const BonePose poses[] = {STILL, TURNED, STILL}; // one bone, three samples
    AnimationData looping{"a/Loop", 1, 2, 1, 3, 15, true, poses};
    CHECK(looping.length() == 3);
    CHECK(looping.pose(0, fx12::fromRaw(ONE + 2048)) == blendPoses(TURNED, STILL, fx12::fromRaw(2048)));
    CHECK(looping.pose(0, fx12::fromRaw(2 * ONE + 2048)) == STILL); // last into first: both still
    CHECK(looping.pose(0, fx12(4)) == TURNED);                      // past the end: around again

    AnimationData once{"a/Once", 2, 2, 1, 3, 15, false, poses};
    CHECK(once.length() == 2);
    CHECK(once.pose(0, fx12::fromRaw(2 * ONE + 2048)) == STILL); // holds the last
    CHECK(once.pose(0, fx12(9)) == STILL);
}
