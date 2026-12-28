#include "duality/platform/screen_plan.h"

#include "duality/core/hash.h"

ScreenPlan ScreenPlan::standard()
{
    ScreenPlan p;
    p.names[2] = core::hashName("Front");
    p.names[3] = core::hashName("Back");
    return p;
}

int ScreenPlan::layerNamed(uint32_t name) const
{
    for (int bg = 0; bg < BG_COUNT; bg++)
        if (names[bg] == name && roleHasName(roles[bg]))
            return bg;
    return -1;
}

int ScreenPlan::layerWith(LayerRole role) const
{
    for (int bg = 0; bg < BG_COUNT; bg++)
        if (roles[bg] == role)
            return bg;
    return -1;
}

ScreenPlan ScreenPlan::onSubEngine() const
{
    ScreenPlan p = *this;
    if (p.roles[0] == LayerRole::ThreeD)
        p.roles[0] = p.roles[1] == LayerRole::Debug ? LayerRole::Off : LayerRole::Debug;
    for (LayerRole &role : p.roles)
        if (role == LayerRole::Camera)
            role = LayerRole::Off;
    return p;
}

// Block 0 (0-16 KB) holds the small things: the debug text's tiles (a font: under 4 KB, at the
// start), the text layers' maps (2 KB each, from 4 KB), one Image layer's map (8 KB, from 8 KB).
// Then, in 16 KB blocks: the labels' tiles (two blocks), the bitmaps (four blocks each, the camera's six, from
// the end), the tile pool (the blocks left at the end, contiguous). A second Image layer's map
// goes in the first free 8 KB below 64 KB (maps can't be higher).
VramLayout layoutVram(const ScreenPlan &wanted, const EngineVram &memory)
{
    ScreenPlan plan = wanted;
    if (!memory.mainEngine) // Off there (onSubEngine), also for a check of the plan as it is written
        for (LayerRole &role : plan.roles)
            if (role == LayerRole::Camera)
                role = LayerRole::Off;
    VramLayout out;
    const int blocks = memory.bgBytes / (16 * 1024) < VRAM_BLOCKS ? memory.bgBytes / (16 * 1024) : VRAM_BLOCKS;
    bool used[VRAM_BLOCKS] = {};
    int debugCount = 0, labelCount = 0, imageCount = 0, bitmapCount = 0, cameraCount = 0;
    for (int bg = 0; bg < BG_COUNT; bg++)
    {
        const LayerRole r = plan.roles[bg];
        const bool text = bg < 2;
        if ((r == LayerRole::Debug || r == LayerRole::Labels) && !text)
            return out.problem = "debug text and labels go on BG0 or BG1", out;
        if (roleHasName(r) && text)
            return out.problem = "Image, Bitmap and Camera layers go on BG2 or BG3 (text layers can't turn)", out;
        // On an engine that doesn't draw 3D (the sub's), BG0 stays off; dual-screen 3D shows the sub's on BG2.
        if (r == LayerRole::ThreeD && bg != 0 && !(bg == 2 && memory.bg2Draws3D))
            return out.problem = memory.bg2Draws3D ? "the 3D picture goes on BG2 on this screen (dual-screen 3D)"
                                                   : "the 3D picture goes on BG0",
                   out;
        if (bg == 2 && memory.bg2ShowsCapture && r != LayerRole::Off)
            return out.problem = "with dual-screen 3D, BG2 shows this screen's 3D picture on every other frame: "
                                 "set BG2 Off",
                   out;
        if (r == LayerRole::Image && !(memory.bgExtPaletteSlots & (1u << bg)))
            return out.problem = "the VRAM recipe gives this screen no extended background palettes: no Image "
                                 "layers (use a Bitmap layer, or another recipe)",
                   out;
        debugCount += r == LayerRole::Debug;
        labelCount += r == LayerRole::Labels;
        imageCount += r == LayerRole::Image;
        bitmapCount += r == LayerRole::Bitmap;
        cameraCount += r == LayerRole::Camera;
    }
    if (debugCount > 1 || labelCount > 1)
        return out.problem = "at most one debug layer and one labels layer", out;
    if (cameraCount > 1)
        return out.problem = "at most one Camera layer", out;
    // (A capture bank follows the engine's memory: the rows past the picture's 192 would show it.)
    if (cameraCount > 0 && memory.bg2ShowsCapture)
        return out.problem = "a Camera layer doesn't go with a VRAM recipe that captures the 3D picture", out;
    for (int bg = 2; bg < BG_COUNT; bg++)
        if (roleHasName(plan.roles[bg]) && plan.names[bg] == 0)
            return out.problem = "an Image, Bitmap or Camera layer needs a name", out;
    if (plan.names[2] && plan.names[2] == plan.names[3] && plan.roles[2] != LayerRole::Off &&
        plan.roles[3] != LayerRole::Off)
        return out.problem = "two layers with the same name", out;

    // The small things in block 0 (unless there are none: two bitmaps may then take it).
    used[0] = debugCount + labelCount + imageCount > 0;
    if (used[0] && blocks < 1)
        return out.problem = "the VRAM recipe gives this screen no background memory: every layer Off (or 3D)", out;
    int nextTextMap = 2; // 4 KB, in 2 KB units
    for (int bg = 0; bg < 2; bg++)
        if (plan.roles[bg] == LayerRole::Debug)
        {
            out.tileBase[bg] = 0;
            out.mapBase[bg] = nextTextMap++;
        }
    // Labels: two blocks of tiles, from block 1.
    for (int bg = 0; bg < 2; bg++)
        if (plan.roles[bg] == LayerRole::Labels)
        {
            if (blocks < 3)
                return out.problem = "labels need 48 KB of background memory; the VRAM recipe gives this screen less",
                       out;
            out.tileBase[bg] = 1;
            out.mapBase[bg] = nextTextMap++;
            used[1] = used[2] = true;
        }
    // Bitmaps: four blocks each, the camera's picture six, from the end down.
    int top = blocks;
    for (int bg = 2; bg < BG_COUNT; bg++)
        if (plan.roles[bg] == LayerRole::Bitmap || plan.roles[bg] == LayerRole::Camera)
        {
            const bool camera = plan.roles[bg] == LayerRole::Camera;
            const int base = top - (camera ? CAMERA_BLOCKS : BITMAP_BLOCKS);
            if (camera && blocks < VRAM_BLOCKS) // (its unused rows must fall past the engine's memory)
                return out.problem = "a Camera layer needs the screen's whole 128 KB of background memory; the VRAM "
                                     "recipe gives this screen less",
                       out;
            if (cameraCount > 0 && bitmapCount > 0)
                return out.problem = "the camera's picture (96 KB) and a bitmap (64 KB) don't both fit", out;
            if (base < 0)
                return out.problem = "a bitmap needs 64 KB of background memory; the VRAM recipe gives this screen less",
                       out;
            for (int b = base; b < top; b++)
                if (used[b])
                    return out.problem = camera ? "the camera's picture (96 KB) doesn't fit beside the labels: "
                                                  "set them Off and use WorldLabel2D for text over it"
                                         : bitmapCount > 1
                                             ? "two bitmaps take all 128 KB: turn BG0 and BG1 off"
                                             : "a bitmap (64 KB) doesn't fit beside the labels",
                           out;
            for (int b = base; b < top; b++)
                used[b] = true;
            out.bitmapBase[bg] = base;
            top = base;
        }
    // Image layers' maps: the first in block 0 (8-16 KB); a second in a free 8 KB below 64 KB.
    bool block0Map = false;
    int pendingMap = -1;
    for (int bg = 2; bg < BG_COUNT; bg++)
        if (plan.roles[bg] == LayerRole::Image)
        {
            if (!block0Map)
            {
                out.mapBase[bg] = 4;
                block0Map = true;
            }
            else
                pendingMap = bg;
        }
    // The tile pool: the free blocks at the top (below the bitmaps), contiguous, at most 1024 tiles.
    if (imageCount > 0)
    {
        int lo = top;
        while (lo > 0 && !used[lo - 1] && (top - (lo - 1)) * 256 <= MAX_POOL_TILES)
            lo--;
        // The second map needs 8 KB below 64 KB outside the pool: take a free block under it, or the pool's
        // lowest block when that is below 64 KB and the pool has more than one.
        if (pendingMap >= 0)
        {
            int mapBlock = -1;
            for (int b = 1; b < 4 && b < blocks && mapBlock < 0; b++)
                if (!used[b] && (b < lo || b >= top))
                    mapBlock = b;
            if (mapBlock < 0 && lo < 4 && top - lo > 1)
                mapBlock = lo++;
            if (mapBlock < 0)
                return out.problem = "no room for a second Image layer's map", out;
            used[mapBlock] = true;
            out.mapBase[pendingMap] = mapBlock * 8; // 16 KB block -> 2 KB units
        }
        if (lo >= top)
            return out.problem = "no room for the Image layers' tiles", out;
        out.poolBase = lo;
        out.poolTiles = (top - lo) * 256;
        for (int b = lo; b < top; b++)
            used[b] = true;
        for (int bg = 2; bg < BG_COUNT; bg++)
            if (plan.roles[bg] == LayerRole::Image)
                out.tileBase[bg] = lo;
    }
    // Dual-screen 3D on the sub engine: one 16-bit line of the picture (512 bytes), which BG2 shows
    // on every screen line. Block 0's room for an Image layer's map (8 KB) if no map is there, else
    // the start of a free block, else the tile pool's last 8 tiles.
    if (plan.roles[2] == LayerRole::ThreeD && memory.bg2Draws3D)
    {
        if (debugCount + labelCount + imageCount > 0 && !block0Map)
            out.threeDLineOffset = 8 * 1024;
        for (int b = 0; b < blocks && out.threeDLineOffset < 0; b++)
            if (!used[b])
                out.threeDLineOffset = b * 16 * 1024;
        if (out.threeDLineOffset < 0 && out.poolTiles > THREE_D_LINE_BYTES / 64)
        {
            out.poolTiles -= THREE_D_LINE_BYTES / 64;
            out.threeDLineOffset = (out.poolBase * 256 + out.poolTiles) * 64;
        }
        if (out.threeDLineOffset < 0)
            return out.problem = "no room for the 3D picture's line (512 bytes of background memory)", out;
    }
    return out;
}
