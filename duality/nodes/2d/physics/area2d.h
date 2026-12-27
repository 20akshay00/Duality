// Area2D: a collision object that detects what enters and leaves it, as in Godot
// (it blocks nothing). The overlap pass (nodes/servers/physics_server.h) tells it, each
// frame, about the areas and bodies on a layer in its mask:
//
//     areaEntered / areaExited (Area2D &)     bodyEntered / bodyExited (PhysicsBody2D &)
//     tilesEntered / tilesExited (TileMapLayer &): a layer's tiles marked `area` in Tiled
//
// Its shape, layer and mask: collision_object2d.h. Walkthroughs:
// docs/learning/spawning-signals-collision.html, section 4; docs/learning/physics.html.

#pragma once

#include "duality/core/memory/engine_limits.h" // DL_TILE_LAYERS
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/collision_object2d.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

/// A region that detects areas and bodies entering and leaving it; it blocks nothing (a coin, a
/// trigger, a hitbox).
///
/// Use an area for anything that should notice contact without stopping movement: a coin, a checkpoint,
/// a trigger that starts a cut-scene, an attack's hitbox against an enemy's area. For something solid,
/// use a `StaticBody2D` or a `CharacterBody2D`.
///
/// It reports through signals, once when an overlap starts and once when it ends: `bodyEntered` and
/// `bodyExited` for bodies, `areaEntered` and `areaExited` for other areas. Only objects on a layer in
/// its `mask` are reported, and `mask` starts at 0, so set it. The signals are usually connected in the
/// scene file:
///
///     "connections": [ { "from": ".", "signal": "bodyEntered", "to": ".", "method": "collect" } ]
///
///     void collect(PhysicsBody2D &body) { if (body.is<Walker>()) queueFree(); }
///
/// Overlaps are checked once a frame, after `process()`: each area against every other collision object,
/// so the cost grows with areas times objects. At most 128 pairs can overlap at once (raise it in
/// Project Settings > Engine limits > Overlapping pairs).
///
/// An area also detects tiles whose collision shape is marked `area` in Tiled: spikes, water, a ladder.
/// `tilesEntered` reports a `TileMapLayer` once, when the area first touches such a tile of it, and
/// `tilesExited` once, when it touches none any more. `tilesTouched()` then lists the cells:
///
///     void hurt(TileMapLayer &layer)   // connected to tilesEntered
///     {
///         MapCell cells[8];
///         const int count = std::min(hitbox->tilesTouched(layer, cells, 8), 8);
///     }
///
/// Solid tiles aren't reported. An area looks for tiles only while one of the two signals is connected,
/// at the cells its shape covers, so a small area costs little on a map of any size. A WorldBoundary
/// area, being endless, detects none.
class Area2D : public CollisionObject2D
{
    DL_NODE(Area2D, CollisionObject2D)

public:
    Area2D() { detects_ = true; }

    /// An area on a layer in this one's mask started (areaEntered) or stopped (areaExited) overlapping
    /// it.
    Signal<Area2D &> areaEntered, areaExited;
    /// A body on a layer in this area's mask started (bodyEntered) or stopped (bodyExited) overlapping
    /// it.
    Signal<PhysicsBody2D &> bodyEntered, bodyExited; // bodies on a layer in its mask
    /// The area touched the first (tilesEntered) or left the last (tilesExited) tile marked `area` of a
    /// tile map layer in its mask.
    ///
    /// On a map read from the card in pieces, tiles count only where the map is loaded, around the
    /// camera; elsewhere the last answer stands.
    Signal<TileMapLayer &> tilesEntered, tilesExited;

    /// Writes up to `capacity` cells of `layer` whose `area` tiles this area touches to `out`, row by row,
    /// and returns how many there are in all (which may be more than `capacity`).
    ///
    /// The area counts where the last physics pass left it. 0 if `layer` isn't in its mask or has its
    /// collision disabled.
    int tilesTouched(const TileMapLayer &layer, MapCell *out, int capacity) const;

private:
    friend class PhysicsServer;
    // One bit per tile map layer, numbered as the PhysicsServer's list (which keeps them in step).
    struct TileLayerBits
    {
        uint32_t words[(DL_TILE_LAYERS + 31) / 32] = {};
        bool get(int i) const { return words[i >> 5] >> (i & 31) & 1; }
        void set(int i, bool on)
        {
            const uint32_t bit = 1u << (i & 31);
            words[i >> 5] = on ? words[i >> 5] | bit : words[i >> 5] & ~bit;
        }
        bool any() const
        {
            for (uint32_t w : words)
                if (w)
                    return true;
            return false;
        }
    };
    TileLayerBits touched_;  // told about: tilesEntered without its tilesExited yet
    TileLayerBits touching_; // found by this frame's pass
};
