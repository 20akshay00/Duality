// Platformer: duality's tile map test game (phase 13; docs/learning/tilemaps.html). Its
// level is maps/level1.tmj, made in Tiled: two tile layers (with collision shapes
// per tile: boxes, slopes, one-way planks), and an object layer that places the
// walker (scenes/walker.scene.json) and coins (scenes/coin.scene.json). The walker
// is a CharacterBody2D: run with left / right, jump with A, B or up (hold for
// higher). The HUD shows the coins and the kind of tile underfoot.
//
// Each node type of the game is a script: one header in source/ (walker.h, coin.h,
// world.h, hud.h), registered by the build (docs/learning/scenes.html, "Scripts").

#pragma once

#include "coin.h"
#include "colours.h"
#include "spinner.h"
#include "walker.h"

#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"

#include <cstdio>
#include <cstring>
#include <iterator>

/// The game's root: the level (the map's scene, as an instance) and the HUD, which shows the coins and
/// the tile underfoot.
class World : public Node2D
{
    DL_NODE(World, Node2D)

public:
    /// The map layer the walker stands on, to read the tile underfoot.
    NodeRef<TileMapLayer> ground; // "Level/Ground"
    /// The player.
    NodeRef<Walker> walker;       // "Level/Objects/Walker"
    /// The HUD line.
    NodeRef<Label> hint;

    void ready() override
    {
        render::setPalette(1, PALETTE, int(std::size(PALETTE)));
        render::setBackdrop(rgb15(17, 24, 31)); // sky
    }

    void process() override
    {
        // The tile under the walker's feet, and what Tiled says it is.
        const TileData tile = ground->cellTileData(ground->worldToMap(walker->globalPosition() + Vector2{0, 9}));
        const char *kind = tile.valid() ? tile.customString("kind") : "air";
        if (std::strcmp(kind, shownKind_) != 0 || coinsCollected != shownCoins_)
        {
            std::snprintf(shownKind_, sizeof shownKind_, "%s", kind);
            shownCoins_ = coinsCollected;
            char text[48];
            std::snprintf(text, sizeof text, "coins: %d   on: %s", coinsCollected, kind);
            hint->setText(text);
        }
    }

private:
    char shownKind_[16] = "";
    int shownCoins_ = -1;
};
