// duality's addition to inkcpp: where a failed inkcpp check goes (system.h, ink_assert). In the ROM,
// the PC host and the tests inkcpp has no exceptions, so a failed check (a full fixed-size array, a
// damaged story file) stops on the engine's crash screen with inkcpp's message. Most of inkcpp's
// messages for a full array don't say which limit, so the engine's story code (duality/story/)
// fills in ink_fail_full_limits, which names the limits at their capacity. A hook, not a call, so
// a game that plays no story doesn't link that code.

#include "duality/core/assert.h"

namespace ink {

void (*ink_fail_full_limits)(char *out, int capacity) = nullptr;

[[noreturn]] void ink_fail_handler(const char *message)
{
    char full[160] = "";
    if (ink_fail_full_limits)
        ink_fail_full_limits(full, int(sizeof full));
    DL_PANIC("ink: %s\n%s%s(A story that outgrows a DL_INK_* limit stops here: third_party/inkcpp/README.md, "
             "\"Limits\", lists them and how to raise one.)", message, full, full[0] ? "\n" : "");
}

} // namespace ink
