// Float cost probe: what one fx12 and one float operation cost on the ARM9 (README.md).
// Raw libnds; the only engine code is fixed.h. The results show on the bottom screen, and the PC
// reads them over Wi-Fi with ../power_button/listen.py ("get N" on UDP port 21102).

#include "duality/core/math/scalar/fixed.h"
#include "kernels.h"

#include <nds.h>
#include <dswifi9.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <algorithm>
#include <bit>
#include <cstdarg>
#include <cstdio>

namespace {

constexpr int PROBE_PORT = 21102;
constexpr int RUNS = 16; // the best run counts: the first ones fill the caches
constexpr int MAX_LINES = 64;
constexpr int LINE_BYTES = 40;

char lines[MAX_LINES][LINE_BYTES];
int lineCount;
u32 runId;

// In DTCM, which the CPU reads without waiting: the loops time the operations, not the memory.
DTCM_BSS int32_t fxA[COUNT], fxB[COUNT], floatA[COUNT], floatB[COUNT], fxMatrix[12], floatMatrix[12];
DTCM_BSS int32_t fxOut[COUNT], floatOut[COUNT];

__attribute__((format(printf, 1, 2))) void logLine(const char *format, ...)
{
    if (lineCount == MAX_LINES)
        return;
    va_list args;
    va_start(args, format);
    vsnprintf(lines[lineCount], LINE_BYTES, format, args);
    va_end(args);
    printf("%s\n", lines[lineCount++]);
}

// Raw fx12 values from 1/16 to `limit` in size, either sign. The floats hold exactly the same values.
void fill(int32_t *fx, int32_t *asFloat, int count, int limit)
{
    static u32 state = 12345;
    for (int i = 0; i < count; i++)
    {
        state = state * 1664525 + 1013904223;
        const int32_t size = 256 + int32_t((state >> 8) % u32(limit * 4096 - 256));
        fx[i] = state >> 31 ? -size : size;
        asFloat[i] = std::bit_cast<int32_t>(float(fx[i]) / 4096);
    }
}

// Timer ticks (33.5 MHz) of the best of RUNS runs.
u32 bestTicks(Kernel kernel, const int32_t *a, const int32_t *b, int32_t *out)
{
    u32 best = ~0u;
    for (int run = 0; run < RUNS; run++)
    {
        const int ime = enterCriticalSection();
        cpuStartTiming(0);
        kernel(a, b, out);
        best = std::min(best, u32(cpuEndTiming()));
        leaveCriticalSection(ime);
    }
    return best;
}

// How many results of the two number types differ by more than their rounding.
int mismatches()
{
    int wrong = 0;
    for (int i = 0; i < COUNT; i++)
    {
        const float f = std::bit_cast<float>(floatOut[i]);
        const float difference = f - float(fxOut[i]) / 4096;
        const float allowed = 0.001f + (f < 0 ? -f : f) * 0.000001f;
        wrong += difference > allowed || difference < -allowed;
    }
    return wrong;
}

struct Row
{
    const char *name;
    Kernel KernelSet::*fx;
    Kernel KernelSet::*asFloat;
    int count;    // operations in one run
    bool matrix;  // the second operand is the matrix; the loop's own cost stays in the figure
    bool numbers; // the results are numbers, not true or false
};

constexpr Row ROWS[] = {
    {"add", &KernelSet::fxAdd, &KernelSet::floatAdd, COUNT, false, true},
    {"mul", &KernelSet::fxMul, &KernelSet::floatMul, COUNT, false, true},
    {"div", &KernelSet::fxDiv, &KernelSet::floatDiv, COUNT, false, true},
    {"less", &KernelSet::fxLess, &KernelSet::floatLess, COUNT, false, false},
    {"3x4*v", &KernelSet::fxTransform, &KernelSet::floatTransform, VECTORS, true, true},
};

// Tenths of a CPU cycle for each operation.
int tenths(u32 ticks, u32 emptyTicks, int cyclesPerTick, int count)
{
    return (int(ticks) - int(emptyTicks)) * cyclesPerTick * 10 / count;
}

void measure(int cyclesPerTick)
{
    logLine("%s MHz, CPU cycles each", cyclesPerTick == 4 ? "134" : "67");
    logLine("       ---Thumb---  --ARM ITCM-");
    logLine("        fx12 float   fx12 float");
    int wrong = 0;
    for (const Row &row : ROWS)
    {
        int cost[4];
        int column = 0;
        for (const KernelSet *set : {&thumbKernels, &armKernels})
        {
            const u32 empty = row.matrix ? 0 : bestTicks(set->empty, fxA, fxB, fxOut);
            const u32 fx = bestTicks(set->*row.fx, fxA, row.matrix ? fxMatrix : fxB, fxOut);
            const u32 asFloat = bestTicks(set->*row.asFloat, floatA, row.matrix ? floatMatrix : floatB, floatOut);
            cost[column++] = tenths(fx, empty, cyclesPerTick, row.count);
            cost[column++] = tenths(asFloat, empty, cyclesPerTick, row.count);
            if (row.numbers)
                wrong += mismatches();
            else
                for (int i = 0; i < COUNT; i++)
                    wrong += fxOut[i] != floatOut[i];
        }
        char cells[4][12];
        for (int i = 0; i < 4; i++)
        {
            const int size = cost[i] < 0 ? -cost[i] : cost[i];
            if (size >= 1000)
                snprintf(cells[i], sizeof cells[i], "%d", cost[i] / 10);
            else
                snprintf(cells[i], sizeof cells[i], "%s%d.%d", cost[i] < 0 ? "-" : "", size / 10, size % 10);
        }
        logLine("%-7s%5s %5s  %5s %5s", row.name, cells[0], cells[1], cells[2], cells[3]);
    }
    logLine("results that differ: %d", wrong);
}

// Answers each "get N" with "run <id> <count>\n" and lines N onward ("<index> <text>\n").
void serveLines(int sock)
{
    char request[32];
    sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int got;
    while ((got = recvfrom(sock, request, sizeof request - 1, 0, reinterpret_cast<sockaddr *>(&from), &fromLength)) > 0)
    {
        request[got] = 0;
        int next = 0;
        if (sscanf(request, "get %d", &next) != 1 || next < 0)
            continue;
        char packet[1400];
        int length = snprintf(packet, sizeof packet, "run %lu %d\n", (unsigned long)runId, lineCount);
        for (int i = next; i < lineCount && length + LINE_BYTES + 8 < int(sizeof packet); i++)
            length += snprintf(packet + length, sizeof packet - length, "%d %s\n", i, lines[i]);
        sendto(sock, packet, length, 0, reinterpret_cast<sockaddr *>(&from), fromLength);
        fromLength = sizeof from;
    }
}

} // namespace

int main()
{
    consoleDemoInit();
    fill(fxA, floatA, COUNT, 500); // products stay inside fx12's range
    fill(fxB, floatB, COUNT, 500);
    fill(fxMatrix, floatMatrix, 12, 2);
    runId = REG_VCOUNT + 1;

    logLine("console: %s", isDSiMode() ? "DSi mode" : "DS mode");
    if (isDSiMode())
        setCpuClock(false);
    measure(2);
    if (isDSiMode())
    {
        setCpuClock(true);
        measure(4);
    }
    logLine("done");

    // Only now: Wi-Fi's interrupts and thread must not run during the measurements.
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY))
        printf("no Wi-Fi: read the screen\n");
    else
        Wifi_AutoConnect();
    int sock = -1;
    while (true)
    {
        cothread_yield_irq(IRQ_VBLANK); // lets dswifi's thread run
        if (sock < 0 && Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED)
        {
            sock = socket(AF_INET, SOCK_DGRAM, 0);
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_port = htons(PROBE_PORT);
            bind(sock, reinterpret_cast<sockaddr *>(&address), sizeof address);
            int on = 1;
            ioctl(sock, FIONBIO, &on);
            printf("Wi-Fi: ready\n");
        }
        if (sock >= 0)
            serveLines(sock);
    }
}
