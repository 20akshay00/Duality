// CharacterBody2D: a body moved by code with a velocity, sliding along what it
// touches (Godot's; physics_body2d.h, docs/learning/physics.html sections 5 and 9):
// floors, walls and ceilings by upDirection and floorMaxAngle; stops on slopes
// (floorStopOnSlope) and follows them down (floorSnapLength).

#pragma once

#include "duality/nodes/2d/physics/physics_body2d.h"

class StaticBody2D;

/// What a character keeps of a moving platform's speed when it jumps or walks off.
enum class PlatformOnLeave : uint8_t
{
    /// All of it.
    Add,
    /// All but a downward part, so a sinking lift doesn't shorten a jump.
    AddUpward,
    /// Nothing.
    DoNothing,
};

DL_ENUM(PlatformOnLeave,
        DL_ENUM_VALUE(PlatformOnLeave, Add),
        DL_ENUM_VALUE(PlatformOnLeave, AddUpward),
        DL_ENUM_VALUE(PlatformOnLeave, DoNothing))

/// A body moved by its code with a velocity, sliding along what it touches (a player, an enemy).
///
/// The node for anything code steers that must not pass through walls: the player, enemies, a ball. Each
/// frame the code sets `velocity` and calls `moveAndSlide()`, which moves the body and slides it along
/// what it touches instead of stopping dead. For a body that bounces, or must know exactly what it hit,
/// `moveAndCollide()` moves it once and returns the contact.
///
///     velocity.x = input::axis("left", "right") * runSpeed;
///     velocity.y = isOnFloor() ? gravity : velocity.y + gravity;
///     if (isOnFloor() && input::pressed("jump"))
///         velocity.y = -jumpSpeed;
///     moveAndSlide();
///
/// After the move, `isOnFloor()`, `isOnWall()` and `isOnCeiling()` say what it touched, `floorNormal()`
/// the floor's slope and `slideCollision()` each contact. `upDirection` says which way is up (a top-down
/// game sets it to zero, so everything is a wall), and `floorMaxAngle` the steepest slope still counted
/// as floor (45 degrees). `floorStopOnSlope` keeps a standing character from sliding down a slope, and
/// `floorSnapLength` keeps a running one on the ground as it goes down slopes and steps.
///
/// Nothing pulls on it: the game adds gravity to `velocity` itself, in pixels per frame (about 60 frames
/// a second). It is blocked by bodies and tiles on its `mask` (layer 1 by default). One frame's move
/// slides along at most 4 surfaces and must be under 512 pixels; it stops at other bodies rather than
/// pushing them.
///
/// Standing on a `StaticBody2D` that moves or turns, it moves along with it, and one that moves into it
/// pushes it, as long as moveAndSlide() is called every frame. `platformVelocity()` is the speed of what it
/// stands on, `platformOnLeave` what a jump keeps of it, and `crushed()` tells when it was pushed
/// against something solid.
class CharacterBody2D : public PhysicsBody2D
{
    DL_NODE(CharacterBody2D, PhysicsBody2D)

public:
    static constexpr int MAX_SLIDES = 4;

    CharacterBody2D() { rides_ = true; }

    /// How far moveAndSlide() moves it each frame, in pixels per frame. Sliding takes away the part
    /// into what it hits.
    Vector2 velocity;            // pixels per frame
    /// Which way is up: a surface whose normal points this way is a floor, the opposite a ceiling.
    Vector2 upDirection{0, -1};  // what "floor" means: a surface whose normal points this way
    /// The steepest slope that is still floor, in degrees (45 by default); steeper is a wall.
    /// @range 0 90 1
    /// @group Floor
    int floorMaxAngle = 4096; // binary radians (32768 = full turn): 45 degrees; steeper is a wall
    /// Standing on a slope with only gravity pulling, stay put instead of sliding down it.
    /// @group Floor
    bool floorStopOnSlope = true;
    /// Keep to the floor: on it last frame and not moving up, look this many pixels down for floor and
    /// move onto it, to follow slopes and steps down. 0: off.
    /// @range 0 32 0.5
    /// @group Floor
    fx12 floorSnapLength = 1;
    /// What it keeps of a moving floor's speed when it leaves it: added to `velocity` once, at the end of the
    /// moveAndSlide() that left the floor. A script that sets `velocity.x` every frame overwrites the
    /// sideways part; add platformVelocity() there to keep it.
    /// @group Floor
    PlatformOnLeave platformOnLeave = PlatformOnLeave::Add;

    /// Moves the body by `velocity` (pixels per frame; call it once a frame), sliding along what it
    /// touches; true if it touched anything.
    ///
    /// On a contact with a body or tile on its `mask`, the rest of the motion and `velocity` lose their
    /// part into the surface (landing stops a fall, a wall stops a run), and it moves on along it, up to
    /// 4 contacts a frame. Each contact is sorted by `upDirection` and `floorMaxAngle` into floor, wall or
    /// ceiling: read them after with isOnFloor(), isOnWall() and isOnCeiling(). Falling straight onto a
    /// floor with floorStopOnSlope, it stops there (velocity zero) instead of sliding down a slope. On the
    /// floor last frame and not moving up, it keeps to floor up to floorSnapLength below.
    bool moveAndSlide();

    /// Whether the last moveAndSlide() touched a floor (or kept to one).
    bool isOnFloor() const { return onFloor_; }
    /// Whether the last moveAndSlide() touched a wall: a surface neither floor nor ceiling.
    bool isOnWall() const { return onWall_; }
    /// Whether the last moveAndSlide() touched a ceiling: a surface facing against `upDirection`.
    bool isOnCeiling() const { return onCeiling_; }
    /// The floor's surface direction (length 1) at the last moveAndSlide()'s floor contact; zero when
    /// not on the floor.
    Vector2 floorNormal() const { return floorNormal_; }

    /// How far the floor it stands on moved in the last frame, at its feet, in pixels; zero on a floor that
    /// is still. In the air, that of the last floor it stood on.
    Vector2 platformVelocity() const { return platformVelocity_; }
    /// Whether a moving body pushed it against something solid in the last frame, and is now more than a
    /// quarter of a pixel into it. What follows is up to the game.
    bool crushed() const { return crushed_; }

    /// How many contacts the last moveAndSlide() had (0 to 4).
    int slideCollisionCount() const { return slideCount_; }
    /// The last moveAndSlide()'s contact `i`, from 0 to slideCollisionCount() - 1, in the order they
    /// happened.
    const KinematicCollision2D &slideCollision(int i) const;

private:
    friend class PhysicsServer; // carryCharacters

    bool onFloor_ = false, onWall_ = false, onCeiling_ = false;
    Vector2 floorNormal_;
    KinematicCollision2D slides_[MAX_SLIDES];
    int slideCount_ = 0;
    bool slid_ = false; // moveAndSlide() ran since the last carryCharacters: without it, no carrying
    bool crushed_ = false;
    const StaticBody2D *floor_ = nullptr; // what it stands on; the server clears it when the body leaves the tree
    Vector2 platformVelocity_;
};
