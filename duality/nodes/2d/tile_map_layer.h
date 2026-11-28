// TileMapLayer: a grid of tiles on one of the screens' image layers (BG2 / BG3),
// as Godot's TileMapLayer (docs/tilemaps.html, section 4).
//
//     { "name": "Ground", "type": "TileMapLayer",
//       "props": { "map": "level1/Ground", "layer": "Back", "screens": "Top" } }
//
// `map` is a TileMapData (render/tile_map_data.h): the cells, and the tile set they come
// from. Maps made in Tiled become scenes with one TileMapLayer per layer (13c).
// The position is the map's top-left corner in world pixels, as Background2D's;
// rotation and scale turn and scale how it is drawn (about that corner), not its
// collision, which stays on the unturned grid. A layer of the screen shows one image: this
// map, a Background2D or the Keyboard (the last one in the tree that overlaps
// the screen; the Keyboard wins). A map may be any size: the screen shows a
// window of it, scrolled by the camera.
//
// Its tile set's image is in the image tile pool of each screen in `screens` while
// the layer is in the tree (shared with every other user of that image).
//
// Collision (13d): the tiles' collision shapes (from Tiled's tile collision editor)
// block bodies whose mask includes `collisionLayer`, while `collisionEnabled`. The
// layer is one object in the PhysicsServer, but a moving body tests only the cells
// under its path. A hit's collider is the layer, with the cell (KinematicCollision2D::
// mapCell). Areas don't detect tiles (yet).

#pragma once

#include "duality/nodes/2d/background2d.h" // ImageLayer, Screens
#include "duality/render/tile_map_data.h"

// A cell's coordinates in a map (Godot's Vector2i for map coordinates).
struct MapCell
{
    int x = 0, y = 0;
    bool operator==(const MapCell &) const = default;
};

/// A grid of tiles from a map made in Tiled, on one of a screen's image layers, its top-left corner at
/// the node.
///
/// The map may be any size: the screen shows the part the camera looks at. Its tiles' collision shapes
/// block bodies. Rotation and scale turn and scale the drawing (about the corner), not the collision.
class TileMapLayer : public Node2D
{
    DL_NODE(TileMapLayer, Node2D)

public:
    /// Which layer shows it: an Image layer's name in the screen plan (the standard plan's: Front, in front
    /// of Back). On a screen whose plan has no such layer it isn't shown (it still collides).
    /// @screenLayer
    const char *layer = "Back";
    /// Whether the picture repeats beyond its edges (Godot's texture_repeat): what a line effect shifts or
    /// tilts in from outside (a WaveEffect's edges, a PerspectiveEffect's distance) is more of the picture,
    /// not nothing. Sizes that divide 512 repeat seamlessly. (Only with such an effect: a plain layer shows
    /// one copy.)
    bool repeat = false;
    /// Whether its tiles' collision shapes block bodies.
    /// @group Collision
    bool collisionEnabled = true;
    /// The physics layers its tiles are on (bits): they block bodies whose mask shares one.
    /// @flags layers
    /// @group Collision
    int collisionLayer = 1; // the physics layers its tiles are on (bits)

    TileMapLayer() = default;
    ~TileMapLayer() override { releaseImage(); }

    /// The map layer shown, as "MAP/LAYER" (a layer of maps/MAP.tmj).
    const TileMapData *map() const { return map_; }
    void setMap(const TileMapData *map);
    /// Which screens may show it. The tile set's image is uploaded to each of them.
    Screens screens() const { return screens_; }
    void setScreens(Screens screens);

    // Map coordinates (Godot's local_to_map / map_to_local): the cell containing a
    // point in this node's space (its top-left corner is (0, 0)), and a cell's middle.
    MapCell localToMap(Vector2 local) const;
    Vector2 mapToLocal(MapCell cell) const;
    // The same from world positions (where the layer is now).
    MapCell worldToMap(Vector2 world) const;

    // A cell's tile (-1: empty, or outside the map), and its flips.
    int cellTile(MapCell cell) const;
    bool cellFlipX(MapCell cell) const;
    bool cellFlipY(MapCell cell) const;
    // A cell's tile, to read its custom data (Godot's get_cell_tile_data); invalid
    // for an empty cell.
    TileData cellTileData(MapCell cell) const;

private:
    void acquireImage();
    void releaseImage();

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    const TileMapData *map_ = nullptr;
    Screens screens_ = Screens::Top;
    bool acquired_ = false;
};
