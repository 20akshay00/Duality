// inkcpp probe: plays big.bin (2000 lines, 250 knots, always choice 0) and prints load time,
// time per getline / choose (mean and worst), heap in use and story size.
#include <nds.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "big_bin.h"

#ifndef BASELINE
#include "story.h"
#include "runner.h"
#include "globals.h"
#include "choice.h"
using namespace ink::runtime;
#endif

static uint32_t micros(uint32_t ticks) { return timerTicks2usec(ticks); }

int main()
{
    consoleDemoInit();
    printf("ink probe\nstory %u bytes\n", (unsigned)big_bin_size);
    uint32_t heap0 = mallinfo().uordblks;

#ifdef BASELINE
    uint32_t sum = 0;
    for (uint32_t i = 0; i < big_bin_size; i++) sum += big_bin[i];
    printf("baseline %lu\n", sum);
#else
    cpuStartTiming(0);
    printf("A from_binary\n");
    story *s = story::from_binary(big_bin, big_bin_size, false);
    printf("B new_globals\n");
    globals g = s->new_globals();
    printf("C new_runner\n");
    runner r = s->new_runner(g);
    printf("D loaded\n");
    uint32_t loadUs = micros(cpuEndTiming());
    uint32_t heapLoaded = mallinfo().uordblks;

    uint32_t lines = 0, chars = 0, choices = 0, tags = 0;
    uint64_t lineTicks = 0, chooseTicks = 0;
    uint32_t worstLine = 0, worstChoose = 0, heapPeak = heapLoaded;
    char last[64] = "";
    while (true) {
        while (r->can_continue()) {
            cpuStartTiming(0);
            const char *text = r->getline_alloc();
            uint32_t t = cpuEndTiming();
            lineTicks += t;
            if (t > worstLine) worstLine = t;
            lines++;
            chars += strlen(text);
            tags += r->num_tags();
            strncpy(last, text, sizeof last - 1);
        }
        uint32_t h = mallinfo().uordblks;
        if (h > heapPeak) heapPeak = h;
        if (r->num_choices() == 0) break;
        cpuStartTiming(0);
        r->choose(0);
        uint32_t t = cpuEndTiming();
        chooseTicks += t;
        if (t > worstChoose) worstChoose = t;
        choices++;
    }

    printf("load %lu us\n", loadUs);
    printf("lines %lu chars %lu tags %lu\n", lines, chars, tags);
    printf("getline mean %lu us\n", micros(lineTicks / (lines ? lines : 1)));
    printf("getline worst %lu us\n", micros(worstLine));
    printf("choose n %lu mean %lu us\n", choices, micros(chooseTicks / (choices ? choices : 1)));
    printf("choose worst %lu us\n", micros(worstChoose));
    printf("heap load %lu B\n", heapLoaded - heap0);
    printf("heap peak %lu B\n", heapPeak - heap0);
    printf("last: %.40s\n", last);
#endif
    printf("done\n");
    while (true) swiWaitForVBlank();
}
