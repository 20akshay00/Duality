#include "duality/asset_pipeline/project/engine_limits_table.h"

#include "duality/asset_pipeline/project/project_file.h" // MAX_LAYER_NAMES
#include "duality/core/memory/engine_limits.h"
#include "duality/nodes/3d/directional_light3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"

// The bytes per unit were measured with the DS compiler (sizeof of the arrays' elements) when the
// table was written; a change to those structs changes them a little, never the order of size.

const std::vector<EngineLimit> &engineLimits()
{
    static const std::vector<EngineLimit> limits{
        // --- Every game -----------------------------------------------------------------------
        {"sceneMemory", "DL_SCENE_MEMORY", "Memory", "Scene memory", DL_SCENE_MEMORY_DEFAULT, 16 * 1024, 8 * 1024 * 1024,
         1024, 1, 0, true,
         "Bytes for the loaded scene's nodes and its ScenePool slots, shared by both screens' scenes and freed "
         "whole at a scene change. 64 KB holds about 650 Sprite2Ds. A scene that doesn't fit stops with a "
         "message as it loads; the PC host's resource monitor (F4) shows how much a scene uses.\n"
         "A DS has 4 MB in all (program, art and sound included), a DSi 16 MB: the linker says when the "
         "program no longer fits."},
        {"frameMemory", "DL_FRAME_MEMORY", "Memory", "Frame memory", DL_FRAME_MEMORY_DEFAULT, 4 * 1024, 1024 * 1024, 1024, 1,
         0, true,
         "Bytes of scratch space for one frame (the list of nodes process() walks), emptied every frame. A "
         "tree with many nodes needs more; when it runs out the game stops with a message."},

        // --- Memory and saves ---------------------------------------------------------------------
        {"saveBytes", "DL_SAVE_BYTES", "Memory and saves", "Save file size", DL_SAVE_BYTES_DEFAULT, 64, 65536, 1, 1, 0,
         false,
         "Bytes per save file, header included. A DL_SAVE struct that doesn't fit is a compile error. Files "
         "are as long as their struct needs; only the read buffer is this big. Lowering it below a save "
         "players already have makes that save unreadable."},

        // --- Scene tree ---------------------------------------------------------------------------
        {"freeQueue", "DL_FREE_QUEUE", "Scene tree", "Nodes freed per frame", DL_FREE_QUEUE_DEFAULT, 16, 4096, 1, 4, 0,
         false, "queueFree() calls one frame can hold. More panics."},
        {"tweens", "DL_TWEENS", "Scene tree", "Tweens", DL_TWEENS_DEFAULT, 4, 1024, 1, 48, 0, false,
         "Tweens running at once, across both screens. Starting one more panics."},
        {"tweenSteps", "DL_TWEEN_STEPS", "Scene tree", "Tween steps", DL_TWEEN_STEPS_DEFAULT, 16, 4096, 1, 44, 0, false,
         "Steps (tweenProperty, tweenInterval, tweenCallback) of all running tweens together. More panics."},
        {"coroutines", "DL_COROUTINES", "Scene tree", "Coroutines", DL_COROUTINES_DEFAULT, 1, 256, 1,
         DL_COROUTINE_FRAME_BYTES_DEFAULT + 32, 0, false,
         "Coroutines running at once (functions waiting at a co_await). Starting one more panics. Each "
         "takes a frame of the coroutine size below."},
        {"coroutineFrameBytes", "DL_COROUTINE_FRAME_BYTES", "Scene tree", "Coroutine size",
         DL_COROUTINE_FRAME_BYTES_DEFAULT, 64, 8192, 8, DL_COROUTINES_DEFAULT, 0, false,
         "Bytes for one coroutine's local variables and waits; the compiler decides how many it needs. A "
         "bigger one panics, naming its size. The resource monitor (F4 in the PC host) shows the largest so far."},
        {"connections", "DL_CONNECTIONS", "Scene tree", "Signal connections", DL_CONNECTIONS_DEFAULT, 16, 4096, 1, 32, 0,
         false, "Signal connections in all, from scene files and code. More panics."},
        {"groupMemberships", "DL_GROUP_MEMBERSHIPS", "Scene tree", "Group memberships",
         DL_GROUP_MEMBERSHIPS_DEFAULT, 16, 4096, 1, 8, 0, false,
         "Nodes in groups, counted once per group a node is in (addToGroup, a scene file's \"groups\"). More "
         "panics."},
        {"cameras", "DL_CAMERAS", "Scene tree", "Camera2Ds", DL_CAMERAS_DEFAULT, 1, 64, 1, 4, 0, false,
         "Camera2D nodes in the tree. More panics."},
        {"inputActions", "DL_INPUT_ACTIONS", "Scene tree", "Input actions", DL_INPUT_ACTIONS_DEFAULT, 8, 256, 1, 12, 0, false,
         "Input actions, the six built-in ones (ui_accept, ...) included. input.json with more is refused by "
         "the build."},
        {"stories", "DL_STORIES", "Scene tree", "Stories", DL_STORIES_DEFAULT, 1, 16, 1, 64, 0, false,
         "ink stories loaded at once (DialogueRunner's story). A story stays loaded across scene changes until "
         "the game unloads it; one more past this panics. Each loaded story also takes its file and about "
         "20 KB of RAM."},

        // --- 2D drawing ---------------------------------------------------------------------------
        {"spritesConsidered", "DL_SPRITES_CONSIDERED", "2D drawing", "Sprites considered", DL_SPRITES_CONSIDERED_DEFAULT,
         128, 4096, 1, 52, 0, false,
         "Visible sprites the renderer looks at per frame before it picks the 128 per screen the hardware "
         "shows. Past it, the rest are not drawn (no panic). Raising it also costs CPU time when that many "
         "are visible."},
        {"ySortChildren", "DL_YSORT_CHILDREN", "2D drawing", "Y-sorted children", DL_YSORT_CHILDREN_DEFAULT, 64, 4096, 1, 4,
         0, false, "Children under y-sorted nodes (ySortEnabled), in all. More panics."},
        {"labels", "DL_LABELS", "2D drawing", "Labels", DL_LABELS_DEFAULT, 8, 1024, 1, 4, 0, false,
         "Label nodes in the tree. More panics."},
        {"labelLength", "DL_LABEL_LENGTH", "2D drawing", "Label length", DL_LABEL_LENGTH_DEFAULT, 15, 127, 1, 0, 0, false,
         "Characters a script can set on one Label (a Keyboard's text: one fewer, for the cursor). Longer text is "
         "cut; text in a scene file may be of any length. "
         "Every Label and Keyboard takes one byte more of scene memory per character."},
        {"worldLabelMemory", "DL_WORLD_LABEL_KB", "2D drawing", "World label memory (KB)", DL_WORLD_LABEL_KB_DEFAULT, 4, 128,
         1, 1024, 0, false,
         "RAM for the pictures of the WorldLabel2Ds in the tree, in KB. A damage number takes 256 bytes, a sign of "
         "64x32 pixels 1 KB. More panics."},
        {"richTextLength", "DL_RICH_TEXT_LENGTH", "2D drawing", "Rich text length", DL_RICH_TEXT_LENGTH_DEFAULT, 31,
         1023, 1, 0, 0, false,
         "Bytes a script or a story can set on one RichTextLabel: its characters, line breaks and markup (a colour takes 4 bytes and its "
         "end 1, a wait 2). Longer text is cut. Every RichTextLabel takes one byte more of scene memory per "
         "byte."},
        {"markupColors", "DL_MARKUP_COLORS", "2D drawing", "Markup colours", DL_MARKUP_COLORS_DEFAULT, 0, 12, 1, 0, 0,
         false,
         "Distinct [color] markup colours one RichTextLabel shows at once. Each costs bitmaps 15 of their 224 "
         "colours (the text and bitmaps share the background palette): 3 leaves them 179. 0 turns colour "
         "markup off and gives them all back. More colours in a text than this stops the game with a message."},
        {"backgrounds", "DL_BACKGROUNDS", "2D drawing", "Background2Ds", DL_BACKGROUNDS_DEFAULT, 4, 256, 1, 20, 0, false,
         "Background2D nodes in the tree. More panics."},
        {"tileLayers", "DL_TILE_LAYERS", "2D drawing", "TileMapLayers", DL_TILE_LAYERS_DEFAULT, 4, 128, 1, 24, 0, false,
         "TileMapLayer nodes in the tree (drawn and collided with). More panics."},
        {"keyboards", "DL_KEYBOARDS", "2D drawing", "Keyboards", DL_KEYBOARDS_DEFAULT, 1, 16, 1, 16, 0, false,
         "Keyboard nodes in the tree. More panics."},
        {"screenWindows", "DL_SCREEN_WINDOWS", "2D drawing", "ScreenWindows", DL_SCREEN_WINDOWS_DEFAULT, 1, 64, 1, 12, 0,
         false,
         "ScreenWindow nodes in the tree. More panics. The hardware still shows two shaped windows per screen."},
        {"lineEffects", "DL_LINE_EFFECTS", "2D drawing", "Line effects", DL_LINE_EFFECTS_DEFAULT, 1, 64, 1, 44, 0, false,
         "LayerEffect, ScreenEffect and RawLineEffect nodes in the tree, of each kind. More panics. Each one "
         "runs 192 times a frame: CPU time, not memory, is what limits them."},
        {"mapChunks", "DL_MAP_CHUNKS", "2D drawing", "Map chunks", DL_MAP_CHUNKS_DEFAULT, 4, 255, 1, 2056, 0, false,
         "Pieces of 32x32 cells of large maps (wider or taller than 64 cells) kept in RAM at once, 2 KB each. "
         "Such maps are read from the card piece by piece as the camera nears them. Too few for the screens' "
         "map layers and pieces are read again and again, which costs time (the resource monitor's map chunk "
         "stalls); more costs RAM. A game without such a map takes none."},
        {"changedCells", "DL_CHANGED_CELLS", "2D drawing", "Changed cells", DL_CHANGED_CELLS_DEFAULT, 16, 65536, 1, 0, 0,
         false,
         "Cells that code can change in one large map read from the card (a TileMapLayer with changeableCells). "
         "Each such layer takes 6 bytes of scene memory per cell of this limit, 6 KB for 1024. Once that many "
         "different cells have changed, setCell() returns false for any other. Maps kept in RAM have no such limit."},

        // --- 3D drawing ---------------------------------------------------------------------------
        {"geometryWords", "DL_GEOMETRY_WORDS", "3D drawing", "3D command list", DL_GEOMETRY_WORDS_DEFAULT, 1024, 65536, 1, 4,
         0, false,
         "Words (4 bytes each) of the frame's own 3D commands: meshes' matrices and materials (about 40 words a "
         "mesh), sprites drawn as quads, raw commands. Meshes themselves don't take room. Full: the game stops "
         "with a message."},
        {"geometryCalls", "DL_GEOMETRY_CALLS", "3D drawing", "3D meshes per frame", DL_GEOMETRY_CALLS_DEFAULT, 32, 2048, 1,
         12, 0, false, "Meshes drawn in one frame. More panics. The hardware's 2048 polygons a frame still apply."},
        {"particles", "DL_PARTICLES", "3D drawing", "Particles", DL_PARTICLES_DEFAULT, 32, 2048, 32, 32, 0, false,
         "Particles alive at once across both screens, handed to emitters in blocks of 32. A layer that finds no "
         "room thins out (no panic)."},
        {"sortedTranslucent", "DL_SORTED_TRANSLUCENT", "3D drawing", "Sorted translucent 3D", DL_SORTED_TRANSLUCENT_DEFAULT,
         8, 256, 1, 0, 28, false,
         "Translucent meshes, sprites and particle layers drawn farthest first per frame. Past it the rest are "
         "drawn unsorted, which can show the wrong one in front; shadow volumes past it are left out. Kept on "
         "the stack while the frame is drawn."},
        {"opaqueSprites3D", "DL_OPAQUE_SPRITES_3D", "3D drawing", "Batched Sprite3Ds", DL_OPAQUE_SPRITES_3D_DEFAULT, 8, 512,
         1, 0, 4, false,
         "Opaque Sprite3Ds drawn together after the walk. Past it each is drawn on its own: the same picture, "
         "more 3D commands. Kept on the stack."},

        // --- Physics and navigation ---------------------------------------------------------------
        {"overlaps", "DL_OVERLAPS", "Physics and navigation", "Overlapping pairs", DL_OVERLAPS_DEFAULT, 16, 2048, 1, 64, 0,
         false, "Pairs of an Area and what it overlaps, tracked at once (2D and 3D each). More panics."},
        {"nearPieces", "DL_NEAR_PIECES", "Physics and navigation", "Pieces near a body", DL_NEAR_PIECES_DEFAULT, 8, 256, 1, 0,
         10, false,
         "Bodies and mesh triangles one 3D moveAndSlide can find near it. More panics. Kept on the stack."},
        {"pathPoints", "DL_PATH_POINTS", "Physics and navigation", "Path points", DL_PATH_POINTS_DEFAULT, 8, 256, 1, 2, 2,
         false,
         "Points one path search returns: the ones nearest the start (a longer path is truncated). Every "
         "NavigationAgent2D and queued search holds this many."},
    };
    return limits;
}

const EngineLimit *findEngineLimit(const std::string &key)
{
    for (const EngineLimit &l : engineLimits())
        if (key == l.key)
            return &l;
    return nullptr;
}

std::string engineLimitProblem(const EngineLimit &limit, long long value)
{
    if (value < limit.minValue || value > limit.maxValue)
        return std::string(limit.label) + ": between " + std::to_string(limit.minValue) + " and " +
               std::to_string(limit.maxValue);
    if (value % limit.step != 0)
        return std::string(limit.label) + ": a multiple of " + std::to_string(limit.step);
    return "";
}

const std::vector<HardwareLimit> &hardwareLimits()
{
    static const std::vector<HardwareLimit> limits{
        {"Sprites per screen", MAX_SPRITES,
         "The sprite table (OAM) has 128 entries per 2D engine. On a screen with 3D, more are drawn as 3D "
         "quads; the PC host's resource monitor (F4) counts what is left out."},
        {"Rotated or scaled sprite matrices per screen", MAX_MATRICES,
         "OAM holds 32 affine matrices per engine; sprites with the same matrix share one."},
        {"Background layers per screen", 4, "Each 2D engine draws BG0 to BG3 (the screen plan says what each is for)."},
        {"3D polygons per frame", GX_MAX_POLYGONS, "The 3D engine's polygon RAM. Past it, polygons are not drawn."},
        {"3D vertices per frame", GX_MAX_VERTICES, "The 3D engine's vertex RAM."},
        {"Directional lights", DirectionalLight3D::MAX_LIGHTS, "The 3D engine has four light slots."},
        {"SubViewport pictures", SubViewport::MAX_VIEWPORTS, "What the ViewportCapture VRAM bank holds."},
        {"Sound channels", 16, "The sound hardware mixes 16 channels; music and effects share them."},
        {"Collision layers", MAX_LAYER_NAMES, "A layer and mask are one 32-bit number each."},
    };
    return limits;
}
