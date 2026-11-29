// CharacterBody2D: a body moved by code with a velocity, sliding along what it
// touches (Godot's; physics_body2d.h, docs/physics.html sections 5 and 9):
// floors, walls and ceilings by upDirection and floorMaxAngle; stops on slopes
// (floorStopOnSlope) and follows them down (floorSnapLength).

#pragma once

#include "duality/nodes/2d/physics_body2d.h"

/// A body moved by its code with a velocity, sliding along what it touches (a player, an enemy).
///
/// moveAndSlide() moves it by velocity; isOnFloor(), isOnWall() and isOnCeiling() say what it touched.
class CharacterBody2D : public PhysicsBody2D
{
    DL_NODE(CharacterBody2D, PhysicsBody2D)

public:
    static constexpr int MAX_SLIDES = 4;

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

    /// How many contacts the last moveAndSlide() had (0 to 4).
    int slideCollisionCount() const { return slideCount_; }
    /// The last moveAndSlide()'s contact `i`, from 0 to slideCollisionCount() - 1, in the order they
    /// happened.
    const KinematicCollision2D &slideCollision(int i) const;

private:
    bool onFloor_ = false, onWall_ = false, onCeiling_ = false;
    Vector2 floorNormal_;
    KinematicCollision2D slides_[MAX_SLIDES];
    int slideCount_ = 0;
};
