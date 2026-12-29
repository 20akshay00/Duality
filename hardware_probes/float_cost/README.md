# Float cost probe

Measures what one operation costs on the ARM9 with `fx12` and with `float`, which the DS computes in
software. It is a raw libnds ROM; the only engine code in it is `duality/core/math/scalar/fixed.h`.

## What it measures

Each operation runs 240 times in a loop, and the best of 16 runs counts. Add, multiply, divide and
compare have the cost of the same loop without an operation taken off. `3x4*v` is a whole point through a
3x4 matrix (9 multiplications, 9 additions), its loop included.

- **Thumb**: how the engine compiles ordinary code, in main RAM. Thumb has no 64-bit multiply
  instruction, so an fx12 multiplication there is a call to `__aeabi_lmul`.
- **ARM ITCM**: how it compiles `DL_HOT` code. The software float routines stay in main RAM.

The operands and results are in DTCM, the caches are warm and interrupts are off, so these are best cases:
in a game, cache misses come on top. A figure can be off by a cycle or two, because the loop itself
changes a little with the operation in it. "Results that differ" compares each pair of answers and
must be 0.

On a DSi in DSi mode the table comes twice, at 67 and at 134 MHz.

## Running it

`build` here, then start `duality-float-cost.nds`. The table shows on the bottom screen. To read it on the
PC instead, once the console has joined the Wi-Fi:

    python ../power_button/listen.py OUT.txt --to ADDRESS

## Results

CPU cycles for each operation.

**DSi in DSi mode**, 2026-12-30, 0 results that differ. The figures are the same at 67 and 134 MHz, except where two are
given (67 / 134 MHz):

| | Thumb `fx12` | Thumb `float` | ARM ITCM `fx12` | ARM ITCM `float` |
|---|---|---|---|---|
| add | 2.0 | 56.1 | 2.0 | 54.1 |
| multiply | 23.0 | 37.0 | 7.0 | 35.0 |
| divide | 122 / 212 | 132 | 107 / 193 | 130 |
| compare (`<`) | 4.5 | 54.0 | 4.0 | 52.0 |
| point through a 3x4 matrix | 279 | 875 | 90.6 | 854 |

An fx12 division waits for the hardware divider, which takes 34 bus cycles
([GBATEK](https://problemkaputt.de/gbatek.htm#dsmaths)) whatever the CPU's clock. That is 68 CPU cycles at 67 MHz and
136 at 134 MHz, where an fx12 division is slower than a `float` one.

melonDS, DS mode (67 MHz), 2026-12-30, 0 results that differ:

| | Thumb `fx12` | Thumb `float` | ARM ITCM `fx12` | ARM ITCM `float` |
|---|---|---|---|---|
| add | 0.0 | 68.0 | 1.0 | 66.1 |
| multiply | 20.0 | 44.0 | 5.0 | 40.0 |
| divide | 107 | 169 | 104 | 165 |
| compare (`<`) | 5.5 | 61.0 | 3.0 | 60.0 |
| point through a 3x4 matrix | 246 | 1035 | 78.7 | 1001 |
