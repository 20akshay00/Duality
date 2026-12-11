// CharacterBody3D: a body moved by code with a velocity, sliding along what it touches (Godot's;
// the 3D twin of character_body2d.h): floors, walls and ceilings by upDirection and floorMaxAngle;
// stops on slopes (floorStopOnSlope) and follows them down (floorSnapLength).
//
// Unlike Godot it doesn't cast ahead: moveAndSlide moves in short steps and pushes the body out of what
// it overlaps (core/math/geometry/segment_push_out.h), several times cheaper on the DS
// (docs/walk-slowdown-findings.md). moveAndCollide keeps the exact casts.

#pragma once

#include "duality/nodes/3d/physics/physics_body3d.h"

/// A body moved by its code with a velocity, sliding along what it touches (a player, an enemy).
///
/// Each frame the code sets `velocity` and calls `moveAndSlide()`, which moves the body and slides it
/// along what it touches instead of stopping dead:
///
///     Vector2 stick = input::vector("left", "right", "up", "down") * runSpeed;
///     velocity.x = stick.x;
///     velocity.z = stick.y;
///     velocity.y = isOnFloor() ? -gravity : velocity.y - gravity;
///     if (isOnFloor() && input::pressed("jump"))
///         velocity.y = jumpSpeed;
///     moveAndSlide();
///
/// After the move, `isOnFloor()`, `isOnWall()` and `isOnCeiling()` say what it touched, `floorNormal()`
/// the floor's slope and `slideCollision()` each contact. `upDirection` says which way is up, and
/// `floorMaxAngle` the steepest slope still counted as floor (45 degrees). `floorStopOnSlope` keeps a
/// standing character from sliding down a slope, and `floorSnapLength` keeps a running one on the ground
/// as it goes down slopes and steps.
///
/// Nothing pulls on it: the game adds gravity to `velocity` itself, in metres per frame (about 60 frames
/// a second, so 9.8 m/s/s is about 0.0027 per frame each frame). Its shape must be a Sphere or a Capsule.
/// It moves in steps of at most half its radius and is pushed back out of whatever it overlaps, so a
/// fast fall can't pass through a floor; a long move costs more steps. It reports at most 4 contacts a
/// frame, and at most 48 bodies and mesh triangles may lie near one frame's path (more panics). It stops
/// at other bodies rather than pushing them; a Mesh body it meets must be scaled the same along x, y and z.
class CharacterBody3D : public PhysicsBody3D
{
    DL_NODE(CharacterBody3D, PhysicsBody3D)

public:
    static constexpr int MAX_SLIDES = 4;

    CharacterBody3D() { shape = CollisionShape3D::Capsule; }

    /// How far moveAndSlide() moves it each frame, in metres per frame. Sliding takes away the part
    /// into what it hits.
    Vector3 velocity;
    /// Which way is up: a surface whose normal points this way is a floor, the opposite a ceiling.
    /// Length 1; zero makes every surface a wall.
    Vector3 upDirection = Vector3::UP;
    /// The steepest slope that is still floor, in degrees (45 by default); steeper is a wall.
    /// @range 0 90 1
    /// @group Floor
    int floorMaxAngle = 4096; // binary radians (32768 = full turn): 45 degrees
    /// Standing on a slope with only gravity pulling, stay put instead of sliding down it; and on any
    /// floor, the part of `velocity` pressing down into it ends there instead of turning into speed down
    /// the slope (only the sideways part follows the floor).
    /// @group Floor
    bool floorStopOnSlope = true;
    /// Keep to the floor: on it last frame and not moving up, look this many metres down for floor and
    /// move onto it, to follow slopes and steps down. 0: off.
    /// @range 0 2 0.01
    /// @group Floor
    fx12 floorSnapLength = 0.1;

    /// Moves the body by `velocity` (metres per frame; call it once a frame), sliding along what it
    /// touches; true if it touched anything.
    ///
    /// On a contact with a body on its `mask`, the rest of the motion and `velocity` lose their part into
    /// the surface (landing stops a fall, a wall stops a run), and it moves on along it, up to 4 contacts
    /// a frame. Each contact is sorted by `upDirection` and `floorMaxAngle` into floor, wall or ceiling:
    /// read them after with isOnFloor(), isOnWall() and isOnCeiling(). Falling straight onto a floor with
    /// floorStopOnSlope, it stops there (velocity zero) instead of sliding down a slope. On the floor last
    /// frame and not moving up, it keeps to floor up to floorSnapLength below.
    bool moveAndSlide();

    /// Whether the last moveAndSlide() touched a floor (or kept to one).
    bool isOnFloor() const { return onFloor_; }
    /// Whether the last moveAndSlide() touched a wall: a surface neither floor nor ceiling.
    bool isOnWall() const { return onWall_; }
    /// Whether the last moveAndSlide() touched a ceiling: a surface facing against `upDirection`.
    bool isOnCeiling() const { return onCeiling_; }
    /// The floor's surface direction (length 1) at the last moveAndSlide()'s floor contact; zero when
    /// not on the floor.
    Vector3 floorNormal() const { return floorNormal_; }

    /// How many contacts the last moveAndSlide() had (0 to 4).
    int slideCollisionCount() const { return slideCount_; }
    /// The last moveAndSlide()'s contact `i`, from 0 to slideCollisionCount() - 1, in the order they
    /// happened.
    const KinematicCollision3D &slideCollision(int i) const;

private:
    bool onFloor_ = false, onWall_ = false, onCeiling_ = false;
    Vector3 floorNormal_;
    KinematicCollision3D slides_[MAX_SLIDES];
    int slideCount_ = 0;
};
