// The sound run (docs/learning/sound.html): every sound under a game's sounds/ folder into the generated
// sound.cpp. Effects and modules are prepared in a work folder and packed by mmutil (Maxmod's utility,
// from BlocksDS) into one soundbank, for the DS or for the PC host's headless Maxmod; chip sounds are
// compiled in; streamed recordings are written as STREAM_OUT/sounds/NAME.dls (re-encoded only when the
// recording or its import settings are newer), and stale .dls files there are removed.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"

#include <string>

// `work` is emptied first. `target`: "ds" or "pc". `streamOut` may be empty when nothing streams.
GeneratedCpp makeSoundCpp(const std::string &root, const std::string &work, const std::string &mmutil,
                          const std::string &target, const std::string &streamOut);
