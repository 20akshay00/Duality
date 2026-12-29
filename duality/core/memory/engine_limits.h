// The engine's fixed sizes that a game may change: every pool, list and block the engine
// reserves before the game starts (no heap during gameplay). Each is a macro with a default
// (DL_..._DEFAULT: the tools read that, since some are built with other values).
// A game sets them in project.json's "limits" (the editor's Project Settings > Engine limits);
// the build passes them as -DDL_...=N and compiles the engine files they reach for that game, apart
// from the objects games share. dllimits finds those files by a limit's name in the text, so use a limit by its
// name, never in an #if or pasted together with ## (tools/check_limit_reach.sh checks the result).
//
// What each one costs, its allowed range and its help text: asset_pipeline/project/engine_limits_table.cpp
// (the editor and the build read that). A new limit goes in both places.
// Defaults must not change lightly: every game without its own value gets the new one.

#pragma once

// --- Memory ---------------------------------------------------------------------------------

// Bytes of scene memory: the scene's nodes, ScenePool slots. 64 KB holds about 650 Sprite2Ds.
#define DL_SCENE_MEMORY_DEFAULT (64 * 1024)
#ifndef DL_SCENE_MEMORY
#define DL_SCENE_MEMORY DL_SCENE_MEMORY_DEFAULT
#endif
// Bytes of frame memory: scratch space for one pass (the list of nodes process() walks).
#define DL_FRAME_MEMORY_DEFAULT (16 * 1024)
#ifndef DL_FRAME_MEMORY
#define DL_FRAME_MEMORY DL_FRAME_MEMORY_DEFAULT
#endif
// Bytes per save file, header included; a DL_SAVE struct that doesn't fit is a compile error.
#define DL_SAVE_BYTES_DEFAULT 4096
#ifndef DL_SAVE_BYTES
#define DL_SAVE_BYTES DL_SAVE_BYTES_DEFAULT
#endif

// --- The scene tree -------------------------------------------------------------------------

// queueFree() calls one frame can hold.
#define DL_FREE_QUEUE_DEFAULT 128
#ifndef DL_FREE_QUEUE
#define DL_FREE_QUEUE DL_FREE_QUEUE_DEFAULT
#endif
// Tweens running at once, and their steps.
#define DL_TWEENS_DEFAULT 32
#ifndef DL_TWEENS
#define DL_TWEENS DL_TWEENS_DEFAULT
#endif
#define DL_TWEEN_STEPS_DEFAULT 128
#ifndef DL_TWEEN_STEPS
#define DL_TWEEN_STEPS DL_TWEEN_STEPS_DEFAULT
#endif
// Coroutines running at once, and the bytes each frame may take (coroutine.h).
#define DL_COROUTINES_DEFAULT 8
#ifndef DL_COROUTINES
#define DL_COROUTINES DL_COROUTINES_DEFAULT
#endif
#define DL_COROUTINE_FRAME_BYTES_DEFAULT 256
#ifndef DL_COROUTINE_FRAME_BYTES
#define DL_COROUTINE_FRAME_BYTES DL_COROUTINE_FRAME_BYTES_DEFAULT
#endif
// Group memberships ({group, node} pairs) in all.
#define DL_GROUP_MEMBERSHIPS_DEFAULT 128
#ifndef DL_GROUP_MEMBERSHIPS
#define DL_GROUP_MEMBERSHIPS DL_GROUP_MEMBERSHIPS_DEFAULT
#endif
// Signal connections in all.
#define DL_CONNECTIONS_DEFAULT 256
#ifndef DL_CONNECTIONS
#define DL_CONNECTIONS DL_CONNECTIONS_DEFAULT
#endif
// Camera2Ds in the tree.
#define DL_CAMERAS_DEFAULT 8
#ifndef DL_CAMERAS
#define DL_CAMERAS DL_CAMERAS_DEFAULT
#endif
// Input actions, the built-in ones (ui_accept, ...) included.
#define DL_INPUT_ACTIONS_DEFAULT 32
#ifndef DL_INPUT_ACTIONS
#define DL_INPUT_ACTIONS DL_INPUT_ACTIONS_DEFAULT
#endif
// ink stories loaded at once (duality/story/loaded_story.h). Each takes its file and about 20 KB
// while it is loaded.
#define DL_STORIES_DEFAULT 2
#ifndef DL_STORIES
#define DL_STORIES DL_STORIES_DEFAULT
#endif

// --- 2D drawing -----------------------------------------------------------------------------

// Sprites the renderer considers per frame, before it picks the 128 per screen the hardware shows.
#define DL_SPRITES_CONSIDERED_DEFAULT 512
#ifndef DL_SPRITES_CONSIDERED
#define DL_SPRITES_CONSIDERED DL_SPRITES_CONSIDERED_DEFAULT
#endif
// Children under y-sorted nodes, in all.
#define DL_YSORT_CHILDREN_DEFAULT 512
#ifndef DL_YSORT_CHILDREN
#define DL_YSORT_CHILDREN DL_YSORT_CHILDREN_DEFAULT
#endif
// Label nodes in the tree, and the characters one shows (a Keyboard's text is one fewer: the cursor).
#define DL_LABELS_DEFAULT 128
#ifndef DL_LABELS
#define DL_LABELS DL_LABELS_DEFAULT
#endif
#define DL_LABEL_LENGTH_DEFAULT 47
#ifndef DL_LABEL_LENGTH
#define DL_LABEL_LENGTH DL_LABEL_LENGTH_DEFAULT
#endif
// Main RAM for the pictures of every WorldLabel2D (render/2d/sprite_text.h), in KB: half a byte a pixel.
#define DL_WORLD_LABEL_KB_DEFAULT 16
#ifndef DL_WORLD_LABEL_KB
#define DL_WORLD_LABEL_KB DL_WORLD_LABEL_KB_DEFAULT
#endif
// Bytes one RichTextLabel holds (markup takes a few each: render/text/markup_codes.h).
#define DL_RICH_TEXT_LENGTH_DEFAULT 255
#ifndef DL_RICH_TEXT_LENGTH
#define DL_RICH_TEXT_LENGTH DL_RICH_TEXT_LENGTH_DEFAULT
#endif
// Markup colours one RichTextLabel shows at once: each text palette keeps this many entries of the
// background palette for them, which bitmaps then can't use (15 per colour).
#define DL_MARKUP_COLORS_DEFAULT 3
#ifndef DL_MARKUP_COLORS
#define DL_MARKUP_COLORS DL_MARKUP_COLORS_DEFAULT
#endif
static_assert(DL_MARKUP_COLORS >= 0 && DL_MARKUP_COLORS <= 12, "DL_MARKUP_COLORS: 0 to 12");
// Background2D, TileMapLayer, Keyboard and ScreenWindow nodes in the tree.
#define DL_BACKGROUNDS_DEFAULT 32
#ifndef DL_BACKGROUNDS
#define DL_BACKGROUNDS DL_BACKGROUNDS_DEFAULT
#endif
#define DL_TILE_LAYERS_DEFAULT 16
#ifndef DL_TILE_LAYERS
#define DL_TILE_LAYERS DL_TILE_LAYERS_DEFAULT
#endif
#define DL_KEYBOARDS_DEFAULT 4
#ifndef DL_KEYBOARDS
#define DL_KEYBOARDS DL_KEYBOARDS_DEFAULT
#endif
#define DL_SCREEN_WINDOWS_DEFAULT 8
#ifndef DL_SCREEN_WINDOWS
#define DL_SCREEN_WINDOWS DL_SCREEN_WINDOWS_DEFAULT
#endif
// LayerEffect, ScreenEffect and RawLineEffect nodes in the tree, of each kind.
#define DL_LINE_EFFECTS_DEFAULT 8
#ifndef DL_LINE_EFFECTS
#define DL_LINE_EFFECTS DL_LINE_EFFECTS_DEFAULT
#endif
// Chunks of 32x32 cells (2 KB each) of streamed maps held in RAM at once (render/2d/map_chunk_cache.h).
#define DL_MAP_CHUNKS_DEFAULT 32
#ifndef DL_MAP_CHUNKS
#define DL_MAP_CHUNKS DL_MAP_CHUNKS_DEFAULT
#endif
// Cells a game may change in one streamed map (render/2d/cell_overrides.h): 6 bytes each of scene memory, taken
// only by a TileMapLayer with changeableCells whose map is streamed.
#define DL_CHANGED_CELLS_DEFAULT 1024
#ifndef DL_CHANGED_CELLS
#define DL_CHANGED_CELLS DL_CHANGED_CELLS_DEFAULT
#endif

// --- 3D drawing -----------------------------------------------------------------------------

// Words of the frame's 3D command list (GeometryList). Meshes don't take room in it: they are sent
// from where they are (calls); it holds their matrices and materials (about 40 words a mesh), sprites
// drawn as quads and raw commands. 8192 words (32 KB) hold about 800 raw triangles with a colour per vertex.
#define DL_GEOMETRY_WORDS_DEFAULT 8192
#ifndef DL_GEOMETRY_WORDS
#define DL_GEOMETRY_WORDS DL_GEOMETRY_WORDS_DEFAULT
#endif
// Meshes drawn in one frame (the list's call table).
#define DL_GEOMETRY_CALLS_DEFAULT 256
#ifndef DL_GEOMETRY_CALLS
#define DL_GEOMETRY_CALLS DL_GEOMETRY_CALLS_DEFAULT
#endif
// Particles alive at once across the stage (ParticlePool, handed out in blocks of 32; at most 2048).
#define DL_PARTICLES_DEFAULT 384
#ifndef DL_PARTICLES
#define DL_PARTICLES DL_PARTICLES_DEFAULT
#endif
// Translucent meshes, sprites and particle layers sorted farthest first per frame (past it: unsorted).
// On the stack.
#define DL_SORTED_TRANSLUCENT_DEFAULT 64
#ifndef DL_SORTED_TRANSLUCENT
#define DL_SORTED_TRANSLUCENT DL_SORTED_TRANSLUCENT_DEFAULT
#endif
// Opaque Sprite3Ds drawn together after the walk (past it: each on its own, slower). On the stack.
#define DL_OPAQUE_SPRITES_3D_DEFAULT 64
#ifndef DL_OPAQUE_SPRITES_3D
#define DL_OPAQUE_SPRITES_3D DL_OPAQUE_SPRITES_3D_DEFAULT
#endif

// --- Physics and navigation -----------------------------------------------------------------

// Overlapping pairs the physics pass tracks (2D and 3D each).
#define DL_OVERLAPS_DEFAULT 128
#ifndef DL_OVERLAPS
#define DL_OVERLAPS DL_OVERLAPS_DEFAULT
#endif
// Bodies and mesh triangles one 3D moveAndSlide can find near it. On the stack.
#define DL_NEAR_PIECES_DEFAULT 48
#ifndef DL_NEAR_PIECES
#define DL_NEAR_PIECES DL_NEAR_PIECES_DEFAULT
#endif
// Points one path search returns (the ones nearest the start; a longer path is truncated).
#define DL_PATH_POINTS_DEFAULT 32
#ifndef DL_PATH_POINTS
#define DL_PATH_POINTS DL_PATH_POINTS_DEFAULT
#endif
