// TileMapLayer: a grid of tiles on one of the screens' image layers (BG2 / BG3),
// as Godot's TileMapLayer (docs/learning/tilemaps.html, section 4).
//
//     { "name": "Ground", "type": "TileMapLayer",
//       "props": { "map": "level1/Ground", "layer": "Back", "screens": "Top" } }
//
// `map` is a TileMapData (render/2d/tile_map_data.h): the cells, and the tile set they come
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
// mapCell). Shapes marked `area` in Tiled block nothing; an Area2D whose mask includes
// `collisionLayer` detects them (area2d.h, tilesEntered).
//
// Changing cells (E7a): with `changeableCells` the layer copies the map's cells into scene memory on
// entering the tree, and map() is that copy. Everything that reads cells reads map(), so the picture,
// collision, areas and navigation follow; source_ is the map as made, untouched. The memory goes with the
// scene. site/internals/rendering-2d.md, "Maps that change".

#pragma once

#include "duality/nodes/2d/canvas/background2d.h" // ImageLayer, Screens
#include "duality/render/2d/tile_map_data.h"

#include <optional>

// A cell's coordinates in a map (Godot's Vector2i for map coordinates).
struct MapCell
{
    int x = 0, y = 0;
    bool operator==(const MapCell &) const = default;
};

/// A grid of tiles from a map made in Tiled, on one of a screen's image layers, its top-left corner at
/// the node.
///
/// The map may be any size: the screen shows the part the camera looks at. A layer wider or taller than 64
/// tiles stays on the card and is read in pieces as the camera nears them (`maps/NAME.import.json` with
/// `{ "stream": false }` keeps it in RAM instead; project.json's `mapChunks` limit sets how many pieces stay
/// loaded). Its tiles' collision shapes
/// block bodies. Rotation and scale turn and scale the drawing (about the corner), not the collision.
///
/// The node for levels. Maps are made in Tiled and saved under `maps/`; the build turns each map into a
/// scene with one TileMapLayer per tile layer and a node per object, so `tree()->changeScene("level1")`
/// starts a level. It draws on an image layer, one of the screen's hardware backgrounds (a grid of 8x8-pixel
/// tiles), as a `Background2D` does; choose that one for a single picture rather than a map.
///
/// Code reads the map: the cell under a point, and the custom data set on its tile in Tiled.
///
///     const TileData tile = ground->cellTileData(ground->worldToMap(walker->globalPosition()));
///     const char *kind = tile.valid() ? tile.customString("kind") : "air";
///
/// Collision comes from Tiled's tile collision editor (rectangles, convex polygons of up to 8 points,
/// circles; one-way with a `oneWay` property). A moving body tests only the cells under its path, so
/// hundreds of solid tiles cost a few cells' tests.
///
/// A shape with the bool property `area` set in Tiled (or whose tile has it) blocks nothing. An `Area2D`
/// detects it through `tilesEntered`: spikes, water, a ladder. Its tile can have solid shapes as well.
///
/// With `changeableCells` on, code changes the map while the game runs: digging, breakable blocks, a
/// generated dungeon.
///
///     ground->eraseCell(ground->worldToMap(pickaxe->globalPosition()));
///
/// Tiles may be 8, 16 or 32 pixels. The converter stores each distinct 8x8 tile once, and a screen's two
/// image layers share one pool of 1023 of them with `Background2D`s; a tile set has up to 256 colours.
/// Flipped tiles cost nothing extra. The standard screen plan has two image layers, Front and Back:
/// sprites can be drawn in front of both, between them or behind both, by their `zIndex`.
class TileMapLayer : public Node2D
{
    DL_NODE(TileMapLayer, Node2D)

public:
    /// Which layer shows it: an Image layer's name in the screen plan (the standard plan's: Front, in front
    /// of Back). On a screen whose plan has no such layer it isn't shown (it still collides).
    /// @screenLayer
    const char *layer = "Back";
    /// Whether the picture repeats beyond its edges when a line effect (a WaveEffect, a PerspectiveEffect)
    /// brings in what lies outside them; a plain layer shows one copy. Sizes that divide 512 repeat
    /// seamlessly.
    bool repeat = false;
    /// Whether `setCell()`, `eraseCell()`, `fillCells()` and `makeEmptyMap()` may change its cells. The
    /// layer then keeps its own copy of the map in scene memory, 2 bytes a cell (8 KB for 64x64), made as it
    /// enters the tree. Starting the scene again brings the map back as it was made.
    ///
    /// In Tiled, the layer's bool property `changeableCells` sets it. A map read from the card in pieces
    /// can't change: give it `{ "stream": false }` in `maps/NAME.import.json`.
    bool changeableCells = false;
    /// Whether its tiles' collision shapes block bodies and are detected by areas.
    /// @group Collision
    bool collisionEnabled = true;
    /// The physics layers its tiles are on (bits): they block bodies whose mask shares one, and areas
    /// whose mask shares one detect the tiles marked `area`.
    /// @flags layers
    /// @group Collision
    int collisionLayer = 1; // the physics layers its tiles are on (bits)

    TileMapLayer() = default;
    ~TileMapLayer() override;

    /// The map layer shown, as "MAP/LAYER" (a layer of maps/MAP.tmj).
    const TileMapData *map() const { return map_; }
    void setMap(const TileMapData *map);
    /// Which screens may show it. The tile set's image is uploaded to each of them.
    Screens screens() const { return screens_; }
    void setScreens(Screens screens);

    /// The cell containing a point given in this layer's own pixels (its top-left corner is (0, 0)).
    ///
    /// Points left of or above the map give negative cells.
    MapCell localToMap(Vector2 local) const;
    /// The middle of a cell, in this layer's own pixels (its top-left corner is (0, 0)).
    Vector2 mapToLocal(MapCell cell) const;
    /// The cell under a point in the world, in pixels: `ground->worldToMap(player->globalPosition())`.
    ///
    /// Uses where the layer is now; the layer's own rotation and scale are not taken into account.
    MapCell worldToMap(Vector2 world) const;

    /// A cell's tile: its index in the tile set, or -1 for an empty cell or one outside the map.
    int cellTile(MapCell cell) const;
    /// Whether a cell's tile is drawn mirrored left to right.
    bool cellFlipX(MapCell cell) const;
    /// Whether a cell's tile is drawn upside down.
    bool cellFlipY(MapCell cell) const;
    /// A cell's tile, to read the custom data set on it in Tiled (invalid for an empty cell).
    TileData cellTileData(MapCell cell) const;

    /// Puts a tile of the map's tile set in a cell, -1 for none. Needs `changeableCells`.
    ///
    /// Collision and areas follow at once, the picture this frame. A `NavigationRegion2D` on this layer
    /// follows too, and its agents walk around a new wall. A solid tile isn't kept from covering a body:
    /// check first with `tree()->physics().bodiesInBox(...)`.
    ///
    /// Returns false, changing nothing, for a cell outside the map.
    bool setCell(MapCell cell, int tile, bool flipX = false, bool flipY = false);
    /// Empties a cell. Needs `changeableCells`. Returns false for a cell outside the map.
    bool eraseCell(MapCell cell) { return setCell(cell, -1); }
    /// Puts one tile (-1 for none) in every cell of a rectangle, given by its top-left cell and its size.
    /// Needs `changeableCells`. Any part outside the map is left out.
    ///
    /// One call for a large area costs less to draw than many `setCell()`s.
    void fillCells(MapCell topLeft, int columns, int rows, int tile);
    /// Replaces the map by an empty one of `columns` x `rows` cells, with the same tile set: the start of a
    /// generated level. Needs `changeableCells` and a `map`, which may be a tiny one made for its tile set.
    ///
    /// It takes 2 bytes a cell of scene memory, given back when the scene ends. A second call uses the same
    /// memory again if the map fits in it, so make the largest one first.
    void makeEmptyMap(int columns, int rows);

private:
    // The copy that changes: map_ points at it. Its cells are in scene memory.
    struct ChangeableCopy
    {
        uint16_t *cells = nullptr;
        int capacity = 0; // cells
        CellChanges changes;
        std::optional<TileMapData> data;
    };
    // Makes the copy columns x rows cells, uninitialised, and shows it.
    void resizeCopy(int columns, int rows);
    void copyMap();
    void assertChangeable(const char *what) const;

    void acquireImage();
    void releaseImage();

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    const TileMapData *source_ = nullptr; // the map given
    const TileMapData *map_ = nullptr;    // what is shown: source_, or the copy
    ChangeableCopy *copy_ = nullptr;      // in scene memory, for layers that change only
    Screens screens_ = Screens::Top;
    bool acquired_ = false;
};
