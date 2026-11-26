// CharacterBody2D: a body moved by code with a velocity, sliding along what it
// touches (Godot's; physics_body2d.h, docs/physics.html sections 5 and 9):
// floors, walls and ceilings by upDirection and floorMaxAngle; stops on slopes
// (floorStopOnSlope) and follows them down (floorSnapLength).

#pragma once

#include "duality/nodes/2d/physics_body2d.h"

class CharacterBody2D : public PhysicsBody2D
{
    DL_NODE(CharacterBody2D, PhysicsBody2D)

public:
    static constexpr int MAX_SLIDES = 4;

    Vector2 velocity;            // pixels per frame
    Vector2 upDirection{0, -1};  // what "floor" means: a surface whose normal points this way
    int floorMaxAngle = 4096; // binary radians (32768 = full turn): 45 degrees; steeper is a wall
    // Standing on a slope with a velocity straight down (gravity alone), don't slide
    // down it: the velocity is cancelled instead (Godot's floor_stop_on_slope).
    bool floorStopOnSlope = true;
    // On the floor last frame and not now, without moving up: look this far down for
    // floor and move onto it (Godot's floor_snap_length): follows slopes and steps
    // down instead of leaving them. 0: off.
    fx12 floorSnapLength = 1;

    // Move by velocity; on contact, slide: the rest of the motion and the velocity
    // lose their part into the surface, and it moves again (at most MAX_SLIDES
    // times). True if it touched anything.
    bool moveAndSlide();

    bool isOnFloor() const { return onFloor_; }
    bool isOnWall() const { return onWall_; }
    bool isOnCeiling() const { return onCeiling_; }
    Vector2 floorNormal() const { return floorNormal_; }

    // The contacts of the last moveAndSlide().
    int slideCollisionCount() const { return slideCount_; }
    const KinematicCollision2D &slideCollision(int i) const;

private:
    bool onFloor_ = false, onWall_ = false, onCeiling_ = false;
    Vector2 floorNormal_;
    KinematicCollision2D slides_[MAX_SLIDES];
    int slideCount_ = 0;
};
