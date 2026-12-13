// duality's addition to inkcpp: where a failed inkcpp check goes (system.h, ink_assert). In the ROM,
// the PC host and the tests inkcpp has no exceptions, so a failed check (a full fixed-size array, a
// damaged story file) stops on the engine's crash screen with inkcpp's message. Most of inkcpp's
// messages for a full array don't say which limit, so the screen names where they are listed.

#include "duality/core/assert.h"

namespace ink {

[[noreturn]] void ink_fail_handler(const char *message)
{
    DL_PANIC("ink: %s\n(A story that outgrows a DL_INK_* limit stops here: third_party/inkcpp/README.md, "
             "\"Limits\", lists them and how to raise one.)", message);
}

} // namespace ink
