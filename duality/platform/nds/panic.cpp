// DS crash screen: red top screen, message on the bottom screen, halt.

#include "duality/core/assert.h"
#if defined(DL_LINK)
#include "duality/platform/nds/dsi_link/debug_link.h"
#endif

#include <nds.h>

#include <cstdarg>
#include <cstdio>

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    char message[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof message, fmt, args);
    va_end(args);

    // Force the display into a known state, whatever the game had set up: a crash
    // during a fade to black must still be readable.
    REG_MASTER_BRIGHT = 0;
    REG_MASTER_BRIGHT_SUB = 0;
    REG_BLDCNT = 0;
    REG_BLDCNT_SUB = 0;
    REG_MOSAIC = 0;
    REG_MOSAIC_SUB = 0;
    irqSet(IRQ_VBLANK, nullptr); // no more arming of the line DMAs (platform.cpp, vblankLines)
    dmaStopSafe(0); // the line tables' HBlank DMAs; videoSetMode below turns the windows off
    dmaStopSafe(1);
    dmaStopSafe(2); // the backdrop's
    oamDisable(&oamMain);
    oamDisable(&oamSub);
    videoSetMode(MODE_0_2D);            // top: no layers enabled -> backdrop colour only
    BG_PALETTE[0] = RGB15(16, 0, 0);
    consoleDemoInit();                  // bottom: plain text console
    BG_PALETTE_SUB[0] = RGB15(8, 0, 0);

    printf("\x1b[2J");                  // clear the console
    printf("PANIC\n\n%s\n\nat %s:%d\n", message, file, line);

#if defined(DL_LINK)
    // Debug builds: the PC is told, and the next build sent still replaces this one.
    printf("\nThe next Play replaces it;\nL+R+START+SELECT quits.\n");
    debug_link::afterPanic(message, file, line);
#else
    while (true)
        swiWaitForVBlank();
#endif
}

} // namespace core
