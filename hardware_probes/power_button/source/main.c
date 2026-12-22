// DSi power button probe (C2 step 4, docs/console-plan.md): raw libnds, no engine.
//
// Questions: what MCU register 0x10 holds for a short and a held press, how long the power chip
// waits before it resets or cuts power when the ARM7 does nothing, and how long a 4 KB save takes.
// The ARM7 (arm7/power_probe_arm7.c) sends every power-chip interrupt's raw value and never acts.
// This side logs each one, and after a press a line every 100 ms, to sd:/power_probe.txt, closing
// the file after each line so the last one before the power goes is on the card. The next start
// shows the previous run's log on the top screen (and keeps it as power_probe_prev.txt).

#include <nds.h>
#include <fat.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define PROBE_FIFO FIFO_USER_07
#define HEARTBEAT_FRAMES 6 // 100 ms
#define WATCH_MS 30000     // after a press, log for 30 s, then say the chip waits

static PrintConsole top, bottom;
static char logPath[40], prevPath[40], savePath[40], tmpPath[44];

static u32 nowMs(void)
{
    return (u32)((u64)cpuGetTiming() * 1000 / BUS_CLOCK);
}

// One line to the log file (opened and closed each time: on the card at once) and, if `screen`,
// to the bottom screen.
static void logLine(bool screen, const char *format, ...)
{
    char line[96];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    FILE *f = fopen(logPath, "a");
    if (f)
    {
        fprintf(f, "%s\n", line);
        fclose(f);
    }
    if (screen)
    {
        consoleSelect(&bottom);
        printf("%s%s\n", line, f ? "" : " [log not written]");
    }
}

// A save as duality's save::store writes one: a temporary file, then a rename over the old one.
static u32 timeSave(void)
{
    static u8 data[4096];
    memset(data, 0x5A, sizeof data);
    const u32 start = nowMs();
    FILE *f = fopen(tmpPath, "wb");
    if (!f)
        return 0xFFFFFFFF;
    fwrite(data, 1, sizeof data, f);
    fclose(f);
    remove(savePath);
    rename(tmpPath, savePath);
    return nowMs() - start;
}

// The last lines of the previous run's log, on the top screen.
static void showPreviousLog(void)
{
    consoleSelect(&top);
    FILE *f = fopen(logPath, "r");
    if (!f)
    {
        printf("No earlier run on the card.\n");
        return;
    }
    static char text[4096];
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    const long from = size > (long)sizeof text - 1 ? size - (long)(sizeof text - 1) : 0;
    fseek(f, from, SEEK_SET);
    const size_t length = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[length] = 0;
    // Back from the end over the last 22 lines.
    int lines = 0;
    size_t start = length;
    while (start > 0 && lines < 23)
        if (text[--start] == '\n')
            lines++;
    if (text[start] == '\n')
        start++;
    printf("Previous run (last lines):\n%s", text + start);
    remove(prevPath);
    rename(logPath, prevPath);
}

int main(void)
{
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&top, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&bottom, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);

    consoleSelect(&bottom);
    if (!fatInitDefault())
    {
        printf("fatInitDefault failed: no card to log to.\n");
        while (1)
            swiWaitForVBlank();
    }
    const char *root = isDSiMode() ? "sd:/" : "fat:/";
    snprintf(logPath, sizeof logPath, "%spower_probe.txt", root);
    snprintf(prevPath, sizeof prevPath, "%spower_probe_prev.txt", root);
    snprintf(savePath, sizeof savePath, "%spower_probe_save.bin", root);
    snprintf(tmpPath, sizeof tmpPath, "%spower_probe_save.tmp", root);
    showPreviousLog();

    cpuStartTiming(0);
    logLine(true, "new run; DSi mode: %s", isDSiMode() ? "yes" : "no (needs a DSi in DSi mode)");
    logLine(true, "save 4 KB at rest: %lu ms", timeSave());
    consoleSelect(&bottom);
    printf("Press the power button: a tap,\nthen wait 30 s; or hold it.\nThen start the probe again.\n\n");

    bool pressed = false, done = false;
    u32 pressMs = 0;
    u32 frame = 0;
    while (1)
    {
        swiWaitForVBlank();
        while (fifoCheckValue32(PROBE_FIFO))
        {
            const u32 flags = fifoGetValue32(PROBE_FIFO);
            const u32 t = nowMs();
            logLine(true, "irq: reg 0x10 = 0x%02lX at %lu ms%s", flags, t,
                    (flags & 2) ? " (bit 1: held)" : (flags & 1) ? " (bit 0: tap)" : "");
            if ((flags & 3) && !pressed)
            {
                pressed = true;
                pressMs = t;
                logLine(true, "save 4 KB after the press: %lu ms", timeSave());
            }
        }
        frame++;
        if (pressed && !done && frame % HEARTBEAT_FRAMES == 0)
        {
            const u32 since = nowMs() - pressMs;
            if (since >= WATCH_MS)
            {
                logLine(true, "still on %lu ms after the press: the chip waits for the ARM7", since);
                done = true;
            }
            else
            {
                logLine(false, "alive %lu ms after the press", since);
                consoleSelect(&bottom);
                printf("\x1b[23;0Halive %lu ms after the press   ", since);
            }
        }
    }
}
