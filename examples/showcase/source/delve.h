// Delve (scenes/delve.scene.json, the top screen; not in the hub: `run pc delve`, `build
// START_SCENE=delve`): digging in a map read from the card in chunks (E7b). The layer keeps the changed cells
// alone, and X saves them, so the tunnels are there the next time.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/map_changes.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/save/save.h"

struct DelveSave
{
    MapChanges<960> mine;
    int gold = 0, dug = 0;
    Vector2 position; // of the delver
};
DL_SAVE(DelveSave, mine, gold, dug, position)

inline DelveSave delveSave;

/// The delver: walks, jumps, and digs the ground ahead, above, or below.
class Delver : public CharacterBody2D
{
    DL_NODE(Delver, CharacterBody2D)

public:
    /// The mine.
    NodeRef<TileMapLayer> ground;
    /// Its picture, turned to face where it walks.
    NodeRef<Sprite2D> picture;
    /// Marks the cell a blow would hit.
    NodeRef<Sprite2D> mark;
    /// The line of counts at the top.
    NodeRef<Label> report;
    /// Frames between two blows while B is held.
    /// @range 1 60 1
    int blowFrames = 10;

    /// How much gold it has dug up.
    int gold = 0;
    /// How many blocks of ground it has dug out.
    int dug = 0;

    void ready() override
    {
        setLook(rgb15(15, 22, 29));
        save::load(delveSave, "delve"); // without a save, or a card, delveSave stays as it is
        if (ground->restoreChanges(delveSave.mine))
        {
            position = delveSave.position;
            gold = delveSave.gold;
            dug = delveSave.dug;
        }
        showCounts("");
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("save_progress"))
            store();
        if (input::pressed("load_progress"))
            app::stage().changeScene("delve"); // as the last save left it
        walk();
        const MapCell cell = target();
        mark->position = ground->mapToLocal(cell);
        wait_ -= wait_ > 0;
        if (input::held("brake") && wait_ == 0)
        {
            strike(cell);
            wait_ = blowFrames;
        }
    }

private:
    static constexpr int ROW = 8, DUG = 6, DUG_SHADED = 7, GRASS = 24; // the tile set (make_delve_map.py)

    MapCell struck_{-1, -1};
    int blows_ = 0;
    int wait_ = 0;
    int facing_ = 1;

    void walk()
    {
        const fx12 way = input::axis("move_left", "move_right");
        if (way != 0)
        {
            facing_ = way > 0 ? 1 : -1;
            picture->scale.x = facing_;
        }
        velocity.x = way * fx12(1.5);
        velocity.y += fx12(0.25);
        if (velocity.y > 6)
            velocity.y = 6;
        if (input::pressed("accelerate") && isOnFloor())
            velocity.y = -4;
        moveAndSlide();
    }

    MapCell target() const
    {
        const MapCell here = ground->worldToMap(position);
        if (input::held("move_down"))
            return {here.x, here.y + 1};
        if (input::held("move_up"))
            return {here.x, here.y - 1};
        return {here.x + facing_, here.y};
    }

    int hits(MapCell cell) const
    {
        const TileData tile = ground->cellTileData(cell);
        return tile.valid() ? tile.customInt("hits") : 0;
    }

    void strike(MapCell cell)
    {
        if (cell != struck_)
            blows_ = 0;
        struck_ = cell;
        const int needed = hits(cell);
        if (needed <= 0 || ++blows_ < needed)
            return;
        const int tile = ground->cellTile(cell), worth = ground->cellTileData(cell).customInt("gold");
        const int row = tile >= GRASS ? 0 : tile / ROW;
        if (!ground->setCell(cell, row * ROW + (hits({cell.x, cell.y - 1}) != 0 ? DUG_SHADED : DUG)))
        {
            showCounts("the mine can't hold more tunnels");
            return;
        }
        // The wall below loses the shadow of the ground that is gone.
        const MapCell below{cell.x, cell.y + 1};
        const int wall = ground->cellTile(below);
        if (wall >= 0 && wall < GRASS && wall % ROW == DUG_SHADED)
            ground->setCell(below, wall - DUG_SHADED + DUG);
        gold += worth;
        dug++;
        showCounts("");
    }

    void store()
    {
        const bool fits = ground->storeChanges(delveSave.mine);
        delveSave.gold = gold;
        delveSave.dug = dug;
        delveSave.position = position;
        if (!fits)
            showCounts("too many tunnels to save");
        else
            showCounts(save::store(delveSave, "delve") == save::Result::Stored ? "saved" : "no card to save on");
    }

    void showCounts(const char *news) { report->format("gold %d  dug %d  %s", gold, dug, news); }
};

inline Texture delveMarkTexture = Texture::procedural("delve_mark", 16, 16, [](Canvas &c) {
    for (int i = 0; i < 4; i++) // the corners of a cell
        for (int far : {0, 15})
        {
            c.set(i, far, WHITE);
            c.set(15 - i, far, WHITE);
            c.set(far, i, WHITE);
            c.set(far, 15 - i, WHITE);
        }
});
