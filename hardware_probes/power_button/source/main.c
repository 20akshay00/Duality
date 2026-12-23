// DSi power button probe (C2 step 4, docs/console-plan.md): raw libnds, no engine.
//
// Questions: what MCU register 0x10 holds for a short and a held press, how long the power chip
// waits before it resets or cuts power when the ARM7 does nothing, and how long a 4 KB save takes.
// The ARM7 (arm7/power_probe_arm7.c) sends every power-chip interrupt's raw value and never acts.
//
// Every result is a numbered line, kept in memory and appended to sd:/power_probe.txt (closed after
// each line, so the last one before the power goes is on the card). The PC reads the lines over
// Wi-Fi (listen.py: it asks "get N" on UDP port 21102 about every 100 ms; the probe answers with
// lines N onward), so nobody reads them off the screen. On start the probe first loads the
// previous run's file, which holds the last lines of a run that ended with the power.

#include <nds.h>
#include <dswifi9.h>
#include <fat.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define PROBE_FIFO FIFO_USER_07
#define PROBE_PORT 21102
#define HEARTBEAT_FRAMES 6 // 100 ms
#define WATCH_MS 30000     // after a press, log for 30 s, then say the chip waits
#define MAX_LINES 1024
#define LINE_BYTES 96

static PrintConsole top, bottom;
static char logPath[40], prevPath[40], savePath[40], tmpPath[44];
static char lines[MAX_LINES][LINE_BYTES];
static int lineCount;
static u32 runId; // tells the PC a new run from the same one heard again

static u32 nowMs(void)
{
    return (u32)((u64)cpuGetTiming() * 1000 / BUS_CLOCK);
}

static void keepLine(const char *text)
{
    if (lineCount < MAX_LINES)
        snprintf(lines[lineCount++], LINE_BYTES, "%s", text);
}

// One line kept for the PC, appended to the log file, and, if `screen`, shown on the bottom screen.
static void logLine(bool screen, const char *format, ...)
{
    char line[LINE_BYTES];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    keepLine(line);
    FILE *f = fopen(logPath, "a");
    if (f)
    {
        fprintf(f, "%s\n", line);
        fclose(f);
    }
    if (screen)
    {
        consoleSelect(&bottom);
        printf("%s%s\n", line, f ? "" : " [not on the card]");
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

// The previous run's lines, kept for the PC as "prev| ...", then the file is set aside.
static void loadPreviousLog(void)
{
    FILE *f = fopen(logPath, "r");
    if (!f)
    {
        keepLine("prev| (no earlier run on the card)");
        return;
    }
    char text[LINE_BYTES - 8], line[LINE_BYTES]; // room for "prev| "
    while (fgets(text, sizeof text, f) && lineCount < MAX_LINES / 2)
    {
        text[strcspn(text, "\r\n")] = 0;
        snprintf(line, sizeof line, "prev| %s", text);
        keepLine(line);
    }
    fclose(f);
    remove(prevPath);
    rename(logPath, prevPath);
}

// Waits for the next VBlank while letting dswifi's thread run (swiWaitForVBlank would halt the CPU
// and starve it).
static void waitForVBlank(void)
{
    cothread_yield_irq(IRQ_VBLANK);
}

// Answers each "get N" with "run <id> <count>\n" and lines N onward ("<index> <text>\n"), as many
// as fit one packet.
static void serveLines(int sock)
{
    char request[32];
    struct sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int got;
    while ((got = recvfrom(sock, request, sizeof request - 1, 0, (struct sockaddr *)&from, &fromLength)) > 0)
    {
        request[got] = 0;
        int next = 0;
        if (sscanf(request, "get %d", &next) != 1 || next < 0)
            continue;
        char packet[1400];
        int length = snprintf(packet, sizeof packet, "run %lu %d\n", (unsigned long)runId, lineCount);
        for (int i = next; i < lineCount; i++)
        {
            const int need = snprintf(NULL, 0, "%d %s\n", i, lines[i]);
            if (length + need >= (int)sizeof packet)
                break;
            length += snprintf(packet + length, sizeof packet - length, "%d %s\n", i, lines[i]);
        }
        sendto(sock, packet, length, 0, (struct sockaddr *)&from, fromLength);
        fromLength = sizeof from;
    }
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
    loadPreviousLog();

    cpuStartTiming(0);
    runId = REG_VCOUNT ^ ((u32)time(NULL) << 8);
    logLine(true, "new run; DSi mode: %s", isDSiMode() ? "yes" : "no (needs a DSi in DSi mode)");
    logLine(true, "save 4 KB at rest: %lu ms", timeSave());

    consoleSelect(&top);
    printf("Power button probe (C2)\n\nWi-Fi: Wifi_InitDefault...\n");
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY))
        printf("\x1b[2;0HWifi_InitDefault failed       \n");
    else
    {
        printf("\x1b[2;0HWi-Fi: Wifi_AutoConnect...    \n");
        Wifi_AutoConnect();
    }

    int sock = -1;
    bool pressed = false, done = false;
    u32 pressMs = 0;
    u32 frame = 0;
    while (1)
    {
        waitForVBlank();
        const int status = Wifi_AssocStatus();
        if (sock < 0 && frame % 30 == 0)
        {
            consoleSelect(&top);
            printf("\x1b[2;0HWi-Fi: %-20s %lus\n", ASSOCSTATUS_STRINGS[status], frame / 60);
        }
        if (sock < 0 && status == ASSOCSTATUS_ASSOCIATED)
        {
            sock = socket(AF_INET, SOCK_DGRAM, 0);
            struct sockaddr_in address = {0};
            address.sin_family = AF_INET;
            address.sin_port = htons(PROBE_PORT);
            bind(sock, (struct sockaddr *)&address, sizeof address);
            int on = 1;
            ioctl(sock, FIONBIO, &on);
            logLine(false, "Wi-Fi joined at %lu ms", nowMs());
            fifoSendValue32(PROBE_FIFO, 1); // now the ARM7 takes the power button over
            consoleSelect(&top);
            printf("\x1b[2;0HWi-Fi: ready. Press the power  \nbutton: tap it, or hold it.\n");
        }
        if (sock >= 0)
            serveLines(sock);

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
