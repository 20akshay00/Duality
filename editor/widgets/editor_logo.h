// The duality logo (docs/editor-identity.html, section 2, logo I): a yin-yang in a rounded square,
// pink above and cyan below (the top and bottom screens), each half with a round eye of the
// other's colour, turned 35 degrees. Drawn from its shape at any size as pixel art, like the
// wordmark: a grid of up to 32 x 32 cells, each a whole number of pixels, no smoothing (the same
// grid as the README's banner, docs/media/banner.svg). One definition gives the window's icon (also
// the title bar's) and the Windows icon built into the exe (tools/logo_icon, editor.mk).
//
// Plain C++ (no ImGui, no SDL): the icon tool links it on its own.

#pragma once

#include <cstdint>
#include <vector>

namespace editor_logo {

// The logo as size x size pixels, RGBA, 8 bits each (straight alpha), rows from the top.
std::vector<uint8_t> render(int size);

} // namespace editor_logo
