// The implementations of the single-file audio decoders the sound converter uses
// (third_party/dr_wav, dr_mp3, stb_vorbis), compiled once, here. PC only.
// Their own warnings are silenced; the files stay unmodified.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wtype-limits"

#define DR_WAV_IMPLEMENTATION
#include "third_party/dr_wav/dr_wav.h"

#define DR_MP3_IMPLEMENTATION
#include "third_party/dr_mp3/dr_mp3.h"

#include "third_party/stb_vorbis/stb_vorbis.c"

#pragma GCC diagnostic pop
