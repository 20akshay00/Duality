// Warren (scenes/warren.scene.json, the top screen; not in the hub: `run pc warren`, `build
// START_SCENE=warren`): a map that changes while the game runs (E7). The rooms and tunnels are dug from a seed
// into an empty map (TileMapLayer::makeEmptyMap), and the digger breaks rock and puts it back. The two moles
// follow through NavigationAgent2Ds: walled off they wait, and set out again when a way opens.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstdlib>

inline Texture warrenMoleTexture = Texture::procedural("warren_mole", 16, 16, [](Canvas &c) {
    for (int y = 3; y < 15; y++) // a round body, a pink nose and paws
        for (int x = 2; x < 14; x++)
            if (inDisc(x, y, 16, 18, 11))
                c.set(x, y, BROWN);
    for (int x : {2, 3, 12, 13})
        c.set(x, 12, PINK);
    c.set(7, 9, PINK);
    c.set(8, 9, PINK);
    c.set(5, 7, INK);
    c.set(10, 7, INK);
});

/// The warren: digs its rooms, and carries out the digger's orders.
class Warren : public Node2D
{
    DL_NODE(Warren, Node2D)

public:
    /// The layer it digs into; its map only brings the tile set.
    NodeRef<TileMapLayer> ground;
    /// The digger, who starts in the first room.
    NodeRef<CharacterBody2D> digger;
    /// The first mole, who starts in the fourth room.
    NodeRef<CharacterBody2D> mole1;
    /// The second mole, who starts in the third room.
    NodeRef<CharacterBody2D> mole2;
    /// The line of counts at the top.
    NodeRef<Label> report;
    /// Which warren: the same number digs the same rooms.
    int seed = 1;

    /// How many blocks of rock the digger broke.
    int broken = 0;
    /// How many blocks the digger put back.
    int placed = 0;

    void ready() override
    {
        setLook(rgb15(4, 4, 7));
        dig();
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("swap"))
        {
            seed++;
            dig();
        }
    }

    /// Breaks the rock in a cell, unless it is the warren's edge.
    void breakRock(MapCell cell)
    {
        if (!isRock(cell) || cell.x == 0 || cell.y == 0 || cell.x == COLUMNS - 1 || cell.y == ROWS - 1)
            return;
        ground->setCell(cell, RUBBLE);
        dress({cell.x, cell.y - 1});
        broken++;
        showCounts();
    }

    /// Puts rock in a cell, unless something stands there.
    void placeRock(MapCell cell)
    {
        PhysicsBody2D *body;
        const Vector2 centre = ground->mapToLocal(cell);
        if (isRock(cell) || tree()->physics().bodiesInBox(centre, {8, 8}, 1 | 2, &body, 1) > 0)
            return;
        ground->setCell(cell, ROCK);
        dress(cell);
        dress({cell.x, cell.y - 1});
        placed++;
        showCounts();
    }

private:
    static constexpr int COLUMNS = 48, ROWS = 48, ROOMS = 9;
    enum Tile
    {
        FLOOR,
        PEBBLES,
        ROCK,
        ROCK_FACE,
        RUBBLE,
    };

    bool isRock(MapCell cell) const
    {
        const int tile = ground->cellTile(cell);
        return tile == ROCK || tile == ROCK_FACE;
    }
    // Rock above open floor shows its face.
    void dress(MapCell cell)
    {
        if (isRock(cell))
            ground->setCell(cell, cell.y + 1 < ROWS && !isRock({cell.x, cell.y + 1}) ? ROCK_FACE : ROCK);
    }

    // Rooms joined in a chain, each to the one before by a tunnel with one bend.
    void dig()
    {
        Random random{uint64_t(seed)};
        ground->makeEmptyMap(COLUMNS, ROWS);
        ground->fillCells({0, 0}, COLUMNS, ROWS, ROCK);
        MapCell centres[ROOMS];
        for (int i = 0; i < ROOMS; i++)
        {
            // One room in each ninth of the map, going back and forth, so that no room hides another.
            const int row = i / 3, col = row % 2 ? 2 - i % 3 : i % 3;
            const int w = random.range(5, 11), h = random.range(4, 9);
            const int x = 1 + col * 15 + random.range(0, 16 - w), y = 1 + row * 15 + random.range(0, 16 - h);
            ground->fillCells({x, y}, w, h, FLOOR);
            for (int k = 0; k < 4; k++)
                ground->setCell({x + random.range(0, w), y + random.range(0, h)}, PEBBLES);
            centres[i] = {x + w / 2, y + h / 2};
            if (i > 0)
                tunnel(centres[i - 1], centres[i]);
        }
        for (int y = 0; y < ROWS; y++)
            for (int x = 0; x < COLUMNS; x++)
                dress({x, y});
        digger->position = ground->mapToLocal(centres[0]);
        mole1->position = ground->mapToLocal(centres[3]);
        mole2->position = ground->mapToLocal(centres[2]);
        broken = placed = 0;
        showCounts();
    }
    void tunnel(MapCell from, MapCell to)
    {
        const int left = from.x < to.x ? from.x : to.x, top = from.y < to.y ? from.y : to.y;
        ground->fillCells({left, from.y}, std::abs(to.x - from.x) + 1, 1, FLOOR);
        ground->fillCells({to.x, top}, 1, std::abs(to.y - from.y) + 1, FLOOR);
    }
    void showCounts() { report->format("Warren %d   broken %d   placed %d", seed, broken, placed); }
};

/// The digger: walks with the d-pad, breaks the rock ahead with A and puts rock there with B.
class WarrenDigger : public CharacterBody2D
{
    DL_NODE(WarrenDigger, CharacterBody2D)

public:
    /// The warren it digs in.
    NodeRef<Warren> warren;
    /// Its picture, turned to face where it walks.
    NodeRef<Sprite2D> picture;
    /// Marks the cell ahead.
    NodeRef<Sprite2D> mark;
    /// Walking speed, in pixels per frame.
    fx12 walkSpeed = 1.5;

    void process() override
    {
        const Vector2 way{input::axis("move_left", "move_right"), input::axis("move_up", "move_down")};
        velocity = way * walkSpeed;
        moveAndSlide();
        if (way.x != 0)
        {
            ahead_ = {way.x > 0 ? 1 : -1, 0};
            picture->scale.x = way.x;
        }
        else if (way.y != 0)
            ahead_ = {0, way.y > 0 ? 1 : -1};
        TileMapLayer &ground = *warren->ground;
        const MapCell here = ground.worldToMap(position);
        const MapCell cell{here.x + ahead_.x, here.y + ahead_.y};
        mark->position = ground.mapToLocal(cell);
        if (input::pressed("accelerate"))
            warren->breakRock(cell);
        if (input::pressed("brake"))
            warren->placeRock(cell);
    }

private:
    MapCell ahead_{1, 0};
};

inline Texture warrenMarkTexture = Texture::procedural("warren_mark", 16, 16, [](Canvas &c) {
    for (int i = 0; i < 4; i++) // the corners of a cell
        for (int far : {0, 15})
        {
            c.set(i, far, GOLD);
            c.set(15 - i, far, GOLD);
            c.set(far, i, GOLD);
            c.set(far, 15 - i, GOLD);
        }
});
