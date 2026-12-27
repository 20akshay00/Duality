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
// scene. A streamed map's copy (E7b) reads the same chunks from the card and holds only the cells that
// changed (render/2d/cell_overrides.h). site/internals/rendering-2d.md, "Maps that change".

#pragma once

#include "duality/nodes/2d/canvas/background2d.h" // ImageLayer, Screens
#include "duality/render/2d/tile_map_data.h"

#include <optional>

class AnyMapChanges;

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
/// The changes last until the scene ends. `storeChanges()` puts them in a `MapChanges`, a member of the game's
/// save data, and `restoreChanges()` brings them back.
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
    /// Of a map read from the card in pieces it keeps only the changed cells: up to 1024 of them, in 6 KB of
    /// scene memory (Project Settings > Engine limits > Changed cells).
    ///
    /// In Tiled, the layer's bool property `changeableCells` sets it.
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
    /// Returns false, changing nothing, for a cell outside the map, or on a map read from the card in pieces
    /// once as many cells have changed as the `changedCells` limit allows. A cell counts once however often it
    /// changes, and still counts when it gets its first tile back.
    bool setCell(MapCell cell, int tile, bool flipX = false, bool flipY = false);
    /// Empties a cell. Needs `changeableCells`. Returns false where `setCell()` does.
    bool eraseCell(MapCell cell) { return setCell(cell, -1); }
    /// Puts one tile (-1 for none) in every cell of a rectangle, given by its top-left cell and its size.
    /// Needs `changeableCells`. Any part outside the map is left out.
    ///
    /// One call for a large area costs less to draw than many `setCell()`s. Returns false if some cells kept
    /// their tile because the `changedCells` limit was reached (see `setCell()`).
    bool fillCells(MapCell topLeft, int columns, int rows, int tile);
    /// Replaces the map by an empty one of `columns` x `rows` cells, with the same tile set: the start of a
    /// generated level. Needs `changeableCells` and a `map`, which may be a tiny one made for its tile set.
    ///
    /// It takes 2 bytes a cell of scene memory, given back when the scene ends. A second call uses the same
    /// memory again if the map fits in it, so make the largest one first.
    void makeEmptyMap(int columns, int rows);

    /// Calls `f(cell, tile)` for each cell that differs from the map as made, with its tile now (-1: empty).
    ///
    /// On a map read from the card in pieces it visits every cell that was changed, one that got its first tile
    /// back included. After `makeEmptyMap()` it visits every cell with a tile. Don't change cells inside `f`.
    ///
    ///     int dug = 0;
    ///     ground->forEachChangedCell([&](MapCell, int tile) { dug += tile < 0; });
    template <class F>
    void forEachChangedCell(F f) const
    {
        MapCell cell;
        uint16_t now;
        for (int at = 0; nextChangedCell(at, cell, now);)
            f(cell, tile_cell::tile(now));
    }
    /// Copies the cells that differ from the map as made into `changes`, a `MapChanges` in the game's save data.
    ///
    /// Returns false, leaving `changes` as it was, if there are more than it can hold. The map can have up to
    /// 65,536 cells (256x256). For a level made in code, save what it was made from, such as the random seed.
    bool storeChanges(AnyMapChanges &changes) const;
    /// Puts the cells of `changes` in the map, in `ready()` for example. Needs `changeableCells`.
    ///
    /// Returns false, changing nothing, if nothing was ever stored in `changes`, or if it comes from another map
    /// or from this one at another size. Also returns false if the `changedCells` limit left some cells out.
    bool restoreChanges(const AnyMapChanges &changes);

private:
    // The copy that changes: map_ points at it. Its arrays are in scene memory.
    struct ChangeableCopy
    {
        uint16_t *cells = nullptr; // a map in RAM: every cell
        int capacity = 0;          // cells
        std::optional<CellOverrides> overrides; // a streamed map: the changed cells, and its chunks' cache slots
        uint8_t *slots = nullptr;
        int slotCapacity = 0;
        bool fullLogged = false;
        bool madeEmpty = false; // by makeEmptyMap: every tile is a change
        CellChanges changes;
        std::optional<TileMapData> data; // last, so destroyed first: that writes `slots`
    };
    // Makes the copy columns x rows cells, uninitialised, and shows it.
    void resizeCopy(int columns, int rows);
    void copyMap();
    void copyStreamedMap();
    template <class T>
    T *allocCopyArray(int count, const char *what);
    // Writes a cell inside the map without listing the change; sets `changed` if it was another before. False
    // if there is no room for it.
    bool writeCell(int x, int y, uint16_t cell, bool &changed);
    // The next changed cell from `at` on and what it holds `now`, moving `at` past it; false after the last.
    bool nextChangedCell(int &at, MapCell &cell, uint16_t &now) const;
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
