// The implementations of the art converter's two libraries (third_party/), compiled
// once here, unmodified. PC only.
//
// cute_aseprite stops the program on a failed internal check (assert) and prints
// warnings when a file is damaged. Both are redirected to an exception, which
// readAsepriteMemory (art_converter.cpp) catches and reports as an error for that file.

#include <cassert>
#include <stdexcept>

#define CUTE_ASEPRITE_ASSERT(x)                                                   \
    do                                                                            \
    {                                                                             \
        if (!(x))                                                                 \
            throw std::runtime_error("failed check: " #x);                        \
    } while (0)
#define CUTE_ASEPRITE_WARNING(msg) throw std::runtime_error(msg)
#define CUTE_ASEPRITE_IMPLEMENTATION

// Third-party code, compiled as it is: its warnings are not ours to fix.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wclass-memaccess"
#include "third_party/cute_aseprite/cute_aseprite.h"
#include "third_party/lodepng/lodepng.cpp"
#pragma GCC diagnostic pop
