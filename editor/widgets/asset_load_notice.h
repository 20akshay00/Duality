// The notice the canvas shows while the game's assets convert (AssetLoader, asset_loader.h): what
// is being converted and how far along, in place of the preview on a game's first load, and as one
// line over the old preview on a reload. Its look lives here only, so it can be restyled alone.

#pragma once

#include "editor/project/node_types/converted_assets.h"

// Fills the space left in the current window: the file being converted, "n of m", a bar.
void drawAssetLoadNotice(const AssetLoadProgress::Snapshot &progress);
// One line at the current window's top left, over what is drawn there (the old preview).
void drawAssetLoadLine(const AssetLoadProgress::Snapshot &progress);
