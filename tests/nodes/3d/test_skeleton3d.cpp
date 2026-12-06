// Tests for the skeletal animation nodes' timing (3D-14 part 2, docs/learning/3d.html section 5m): an
// AnimationPlayer crossfading between two animations, its signals and advance(), and a
// BoneAttachment3D following a bone. The data is made by hand: a two-bone skeleton whose second
// bone ("Hand") stands still in one animation and a metre along x in the other.

#include "duality/nodes/3d/animation_player.h"
#include "duality/nodes/3d/bone_attachment3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <cstdlib>

namespace {

constexpr int16_t ONE = 4096;
constexpr int16_t HALF_ROOT = 2896; // sqrt(1/2): a quarter turn's quaternion

constexpr BonePose STILL = {{0, 0, 0}, {0, 0, 0, ONE}};
constexpr BonePose OUT = {{ONE / 2, 0, 0}, {0, HALF_ROOT, 0, HALF_ROOT}}; // stored half size (scaleShift 1): 1 m

const char *const BONE_NAMES[] = {"Root", "Hand"};
const int8_t PARENTS[] = {-1, 0};
const BonePose REST[] = {STILL, STILL};
const SkeletonData SKELETON{"t/Armature", 101, 2, BONE_NAMES, PARENTS, REST, 1};

const BonePose STAY_POSES[] = {STILL, STILL, STILL, STILL};     // two samples
const BonePose REACH_POSES[] = {STILL, OUT, STILL, OUT};         // two samples, both out
const BonePose WAVE_POSES[] = {STILL, STILL, STILL, OUT};        // one second, ends out
const AnimationData STAY{"t/Stay", 102, 101, 2, 2, 15, true, STAY_POSES};
const AnimationData REACH{"t/Reach", 103, 101, 2, 2, 15, true, REACH_POSES};
const AnimationData WAVE{"t/Wave", 104, 101, 2, 2, 1, false, WAVE_POSES};

bool near(fx12 a, fx12 b, int raw = 8) { return std::abs(a.raw() - b.raw()) <= raw; }

struct Counter : Node
{
    int started = 0, finished = 0;
    void onStarted(AnimationPlayer &) { started++; }
    void onFinished(AnimationPlayer &) { finished++; }
};

// root > Skeleton3D (4 m ahead) > Hand (a BoneAttachment3D) > Tip (a metre further along -z), and
// an AnimationPlayer beside the skeleton.
struct Rig
{
    SkeletonEntry skeletonEntry{SKELETON};
    AnimationEntry stay{STAY}, reach{REACH}, wave{WAVE};
    Node root;
    Skeleton3D skeleton;
    BoneAttachment3D hand;
    Node3D tip;
    AnimationPlayer player;
    Counter counter;
    SceneTree tree;

    Rig()
    {
        skeleton.setName("Skeleton3D");
        player.setName("AnimationPlayer");
        skeleton.bones = "t/Armature";
        skeleton.position = {0, 0, -4};
        hand.boneName = "Hand";
        tip.position = {0, 0, -1};
        player.library = "t";
        player.skeleton.setPath("../Skeleton3D");
        root.addChild(player); // before the skeleton: the attachment must still not lag
        root.addChild(skeleton);
        skeleton.addChild(hand);
        hand.addChild(tip);
        player.skeleton.resolve(player);
        player.animationStarted.connect<&Counter::onStarted>(&counter);
        player.animationFinished.connect<&Counter::onFinished>(&counter);
        tree.setRoot(root);
        tree.propagate();
    }
    fx12 handX() const { return skeleton.boneTransform(1).origin.x; }
};

} // namespace

TEST(animation_player_crossfades_with_the_old_one_running)
{
    Rig rig;
    rig.player.play("Stay");
    CHECK(rig.counter.started == 1 && rig.handX() == 0);
    rig.player.play("Stay"); // already playing: carries on, no new start
    CHECK(rig.counter.started == 1);

    rig.player.play("Reach", 1); // over one second
    CHECK(rig.counter.started == 2 && rig.handX() == 0); // all the old one at first
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 0.5)); // half way, in a straight line
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 1, 0)); // done: all the new one
    CHECK(std::string(rig.player.currentAnimation()) == "Reach");

    // Without a time, defaultBlendTime (0: at once).
    rig.player.play("Stay");
    CHECK(rig.handX() == 0);
    rig.player.defaultBlendTime = 0.5;
    rig.player.play("Reach");
    for (int frame = 0; frame < 15; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 0.5));
}

TEST(animation_player_signals_and_advance)
{
    Rig rig;
    rig.player.play("Wave"); // one second, doesn't loop
    CHECK(rig.counter.started == 1 && rig.player.currentAnimationLength() == 1);
    rig.player.pause();
    rig.player.advance(0.5); // paused, stepped by hand
    CHECK(rig.player.currentAnimationPosition() == 0.5 && near(rig.handX(), 0.5));
    rig.player.play(); // resumes: no new start
    CHECK(rig.counter.started == 1);
    rig.player.speedScale = 2;
    rig.player.advance(0.25); // twice as fast: to its end
    CHECK(!rig.player.isPlaying() && rig.counter.finished == 1 && near(rig.handX(), 1, 0));
    rig.player.play(); // finished: from the start again
    CHECK(rig.counter.started == 2 && rig.player.currentAnimationPosition() == 0);
    rig.player.stop();
    rig.player.play();
    CHECK(rig.counter.started == 3);
}

TEST(bone_attachment_follows_its_bone_in_the_same_frame)
{
    Rig rig;
    // At rest the hand is at the skeleton's origin.
    CHECK(rig.hand.globalPosition() == (Vector3{0, 0, -4}));
    rig.player.play("Reach");
    rig.tree.process(); // a frame: the player runs, then the transform pass places the hand
    rig.tree.propagate();
    CHECK(near(rig.hand.globalPosition().x, 1, 0) && rig.hand.globalPosition().z == -4);
    CHECK(near(rig.hand.position.x, 1, 0));                         // its own fields show the bone's
    CHECK(std::abs(rig.hand.rotation.y - 8192) <= 16);               // a quarter turn about y
    // The hand turned a quarter left: its child, a metre along its -z, is a metre along the world's -x.
    CHECK(near(rig.tip.globalPosition().x, 0, 16) && near(rig.tip.globalPosition().z, -4, 16));
    CHECK(rig.hand.bone() == 1);
}
