// Multipass probe (3D-16 part 2, docs/3d-plan.md). Raw libnds, no engine.
//
// One 3D picture is drawn in two frames, the left half then the right half, so each half has the
// hardware's whole polygon and vertex budget (2048 polygons, 6144 vertices per frame). The join is
// StarDust-DS's (read, not copied):
//   left frame:  viewport x 0..127 with the left half of the frustum; capture the 3D alone into the
//                capture bank (mode A).
//   right frame: viewport x 128..255 with the right half; capture blends the 3D (source A) with the
//                capture bank itself (source B) at 16/16. The halves never overlap, so the sum is the
//                whole picture; a pixel where both halves drew comes out brighter.
// The screen never shows the live 3D layer (BG0 off): BG2 shows the other bank, the last finished
// picture, for both frames of a pair; then the banks swap. The text on BG1 still changes every frame.
//
// Banks: C and D take turns as capture bank (LCDC) and BG2 bitmap (main BG 0x06020000); E main BG
// (the top console), H sub BG (the bottom console).
//
// What to look for (top screen):
//   - the colour grid fills the whole screen, with no line down the middle: a bright column means
//     both halves drew it, a dark red one (the backdrop) that neither did;
//   - the rotating square crosses the middle without a step or a tear;
//   - the counters run smoothly (the text is 2D at 60 fps; the 3D picture changes every 2 frames).
// X: one pass at 60 fps instead (the grid has 2560 polygons, over the limit: its bottom rows go missing).
// Y: clear column 128 of the left half's capture before the blend (round 2 measured that the left
//    pass, viewport 0..127, also draws x = 128: a bright line).
// B: the halves' projections derived from the full one (exact) or two separate frustums (round 2:
//    a one-pixel step in the square's edges at the seam).
// A: stop / start the square.

#include <nds.h>
#include <stdio.h>

#define GRID_COLUMNS 64
#define GRID_ROWS 40                   // 2560 quads in strips: 40 * 130 = 5200 vertices
#define BLEND_FULL 16                  // EVA / EVB of 16: the source's whole colour
#define SEAM_ROW 20                    // a screen row through the grid, clear of the square

enum { PASS_SINGLE = 0, PASS_LEFT = 1, PASS_RIGHT = 2 };

static PrintConsole topConsole;
static PrintConsole bottomConsole;
static volatile int vblanks = 0;
static bool captureInC = false;        // which bank the current pair captures into
#ifndef PROBE_CLEAR_SEAM
#define PROBE_CLEAR_SEAM 1             // the start value; a build with 0 checks an emulator without input
#endif
static bool clearSeamColumn = PROBE_CLEAR_SEAM;
static bool derivedHalves = true;

static void countVBlank(void)
{
    vblanks++;
}

static void drawGrid(void)
{
    // At z = -4 the view is about 6.2 x 4.6 units; the grid covers 6.4 x 4.8. Colours stay at
    // most half bright, so a pixel drawn twice (blended 16 + 16) is visibly brighter.
    const int width = floattov16(6.4f) / GRID_COLUMNS;
    const int height = floattov16(4.8f) / GRID_ROWS;
    const int left = -width * GRID_COLUMNS / 2;
    const int top = height * GRID_ROWS / 2;
    for (int row = 0; row < GRID_ROWS; row++)
    {
        int y0 = top - row * height;
        int y1 = y0 - height;
        glBegin(GL_QUAD_STRIP);
        for (int column = 0; column <= GRID_COLUMNS; column++)
        {
            int x = left + column * width;
            glColor3b(column * 120 / GRID_COLUMNS, 30 + row * 90 / GRID_ROWS, 60 + (column & 1) * 40);
            glVertex3v16(x, y0, -floattov16(4.0f));
            glVertex3v16(x, y1, -floattov16(4.0f));
        }
        glEnd();
    }
}

static void drawSquare(int angle)
{
    glPushMatrix();
    glTranslatef32(0, 0, -inttof32(3));
    glRotateZi(angle);
    glBegin(GL_QUADS);
    glColor3b(120, 120, 120); glVertex3v16(-floattov16(0.9f), -floattov16(0.3f), 0);
    glColor3b(120, 120, 120); glVertex3v16( floattov16(0.9f), -floattov16(0.3f), 0);
    glColor3b(20, 120, 20);   glVertex3v16( floattov16(0.9f),  floattov16(0.3f), 0);
    glColor3b(20, 120, 20);   glVertex3v16(-floattov16(0.9f),  floattov16(0.3f), 0);
    glEnd();
    glPopMatrix(1);
}

// The viewport and the part of the frustum that `pass` draws. The full frustum is a 60 degree
// vertical field of view at 4:3, near 0.1, far 40; each half takes its side of it.
static void setPassView(int pass)
{
    const int near = floattof32(0.1f);
    const int top = floattof32(0.05774f);       // near * tan(30 degrees)
    const int right = floattof32(0.07698f);     // top * 4 / 3
    const int far = inttof32(40);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    if (pass == PASS_SINGLE)
    {
        glViewport(0, 0, 255, 191);
        glFrustumf32(-right, right, -top, top, near, far);
    }
    else
    {
        int sign = pass == PASS_LEFT ? 1 : -1;
        if (pass == PASS_LEFT)
            glViewport(0, 0, 127, 191);
        else
            glViewport(128, 0, 255, 191);
        if (derivedHalves)
        {
            // The full frustum, then its half stretched over the viewport in clip space:
            // x' = 2x + w (left) or 2x - w (right). Doubling and adding w are exact in fixed
            // point, so both halves share the full projection's rounding.
            glTranslatef32(sign * inttof32(1), 0, 0);
            glScalef32(inttof32(2), inttof32(1), inttof32(1));
            glFrustumf32(-right, right, -top, top, near, far);
        }
        else
        {
            if (pass == PASS_LEFT)
                glFrustumf32(-right, 0, -top, top, near, far);
            else
                glFrustumf32(0, right, -top, top, near, far);
        }
    }
    glMatrixMode(GL_MODELVIEW);
}

// Run during VBlank, for the frame about to be displayed, which renders `pass`.
static void setUpFrame(int pass)
{
    if (pass == PASS_SINGLE)
    {
        REG_DISPCNT = MODE_5_3D | DISPLAY_BG0_ACTIVE | DISPLAY_BG1_ACTIVE;
        REG_DISPCAPCNT = 0;
        return;
    }

    if (pass == PASS_LEFT)
    {
        // A new pair: the bank the last pair filled is shown, the other one is captured into.
        captureInC = !captureInC;
        if (captureInC)
        {
            vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
            vramSetBankC(VRAM_C_LCD);
        }
        else
        {
            vramSetBankC(VRAM_C_MAIN_BG_0x06020000);
            vramSetBankD(VRAM_D_LCD);
        }
    }

    int bank = captureInC ? DCAP_BANK_VRAM_C : DCAP_BANK_VRAM_D;
    if (pass == PASS_RIGHT && clearSeamColumn)
    {
        // The left pass also drew column 128 (measured: x128 was the sum of both halves).
        // Its capture finished at line 191; clear that column before the blend reads it.
        u16 *leftHalf = captureInC ? VRAM_C : VRAM_D;
        for (int y = 0; y < 192; y++)
            leftHalf[y * 256 + 128] = 0;
    }
    REG_DISPCNT = MODE_5_2D | ENABLE_3D | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE
                | DISPLAY_VRAM_BANK(bank);   // capture source B reads this bank
    if (pass == PASS_LEFT)
        REG_DISPCAPCNT = DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(bank) | DCAP_MODE(DCAP_MODE_A)
                       | DCAP_SRC_A(DCAP_SRC_A_3DONLY) | DCAP_ENABLE;
    else
        REG_DISPCAPCNT = DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(bank) | DCAP_MODE(DCAP_MODE_BLEND)
                       | DCAP_SRC_A(DCAP_SRC_A_3DONLY) | DCAP_SRC_B(DCAP_SRC_B_VRAM)
                       | DCAP_SRC_ADDR(0) | DCAP_A(BLEND_FULL) | DCAP_B(BLEND_FULL) | DCAP_ENABLE;
}

int main(void)
{
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_LCD);
    vramSetBankC(VRAM_C_LCD);
    vramSetBankD(VRAM_D_LCD);
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankH(VRAM_H_SUB_BG);

    // Clear both capture banks (transparent black) so the first frames show nothing stale.
    dmaFillWords(0, VRAM_C, 128 * 1024);
    dmaFillWords(0, VRAM_D, 128 * 1024);

    lcdMainOnTop();
    videoSetMode(MODE_5_3D | DISPLAY_BG1_ACTIVE);
    videoSetModeSub(MODE_0_2D | DISPLAY_BG0_ACTIVE);

    // Top: console on BG1 (bank E) above everything; 3D on BG0; the finished picture on BG2.
    consoleInit(&topConsole, 1, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    REG_BG0CNT = BG_PRIORITY(1);
    REG_BG1CNT = (REG_BG1CNT & ~3) | BG_PRIORITY(0);
    REG_BG2CNT = BG_BMP16_256x256 | BG_BMP_BASE(8) | BG_PRIORITY(1); // 8 * 16 KB = 0x20000
    REG_BG2PA = 1 << 8; REG_BG2PB = 0; REG_BG2PC = 0; REG_BG2PD = 1 << 8;
    REG_BG2X = 0; REG_BG2Y = 0;
    consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 15, 0, false, true);

    BG_PALETTE[0] = RGB15(10, 0, 0);   // the backdrop, dark red: shows where no half drew

    glInit();
    glClearColor(0, 0, 0, 0);          // alpha 0: empty 3D pixels are transparent, captured too
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE);

    bool multipass = true;
    bool spinning = true;
    int angle = 0;
    int frame = 0;
    int pictures = 0;                  // 3D pictures started (one per pair in multipass)
    int sent = -1;                     // the pass flushed last loop: it renders this frame
    int missed = 0;                    // VBlanks the loop slept through (would pair the wrong halves)
    int polygons[3] = { 0, 0, 0 };     // per pass, read before its flush
    int vertices[3] = { 0, 0, 0 };
    irqSet(IRQ_VBLANK, countVBlank);
    irqEnable(IRQ_VBLANK);

    while (1)
    {
        int before = vblanks;
        swiWaitForVBlank();
        if (frame > 0 && vblanks - before > 1)
            missed += vblanks - before - 1;
        if (sent >= 0)
            setUpFrame(sent);

        scanKeys();
        int down = keysDown();
        if (down & KEY_X)
            multipass = !multipass;
        if (down & KEY_Y)
            clearSeamColumn = !clearSeamColumn;
        if (down & KEY_B)
            derivedHalves = !derivedHalves;
        if (down & KEY_A)
            spinning = !spinning;

        int next;
        if (!multipass)
            next = PASS_SINGLE;
        else
            next = sent == PASS_LEFT ? PASS_RIGHT : PASS_LEFT;
        if (next != PASS_RIGHT)
        {
            pictures++;                // both halves of a pair draw the same state
            if (spinning)
                angle += 96;
        }

        setPassView(next);
        glLoadIdentity();
        drawSquare(angle);             // first, so one pass keeps it when the grid overflows
        drawGrid();
        while (GFX_STATUS & BIT(27))   // geometry engine busy: let the counts settle
            ;
        polygons[next] = GFX_POLYGON_RAM_USAGE;
        vertices[next] = GFX_VERTEX_RAM_USAGE;
        glFlush(0);
        sent = next;

        consoleSelect(&topConsole);
        printf("\x1b[0;0H2D frame %6d\n3D picture %6d", frame, pictures);
        printf("\x1b[%d;0H ", 3 + ((frame - 1) & 15));
        printf("\x1b[%d;0H*", 3 + (frame & 15));

        consoleSelect(&bottomConsole);
        printf("\x1b[0;0HMultipass probe (3D-16)\n\n");
        printf("X mode: %s\n", multipass ? "multipass, 30 fps " : "one pass, 60 fps  ");
        printf("Y x128 of left: %s\n", clearSeamColumn ? "cleared" : "kept   ");
        printf("B halves: %s\n", derivedHalves ? "derived (exact)" : "own frustums   ");
        printf("A square %s\n\n", spinning ? "spinning" : "stopped ");
        printf("Submitted: 2560 grid quads + 1\n");
        printf("pass     polygons vertices\n");
        printf("left     %8d %8d\n", polygons[PASS_LEFT], vertices[PASS_LEFT]);
        printf("right    %8d %8d\n", polygons[PASS_RIGHT], vertices[PASS_RIGHT]);
        printf("one pass %8d %8d\n", polygons[PASS_SINGLE], vertices[PASS_SINGLE]);
        printf("(limits      2048     6144)\n");
        // The finished picture around the seam, as captured: row 20 (grid only), columns
        // 124..131. Bit 15 is the 3D's "drawn" bit; a doubled colour is an overlap, 0000 a gap.
        if (multipass)
        {
            const u16 *shown = (const u16 *)0x06020000 + SEAM_ROW * 256;
            printf("row %d around the seam:\n", SEAM_ROW);
            printf("x124 %04X %04X %04X %04X\n", shown[124], shown[125], shown[126], shown[127]);
            printf("x128 %04X %04X %04X %04X\n", shown[128], shown[129], shown[130], shown[131]);
        }
        else
        {
            printf("%-31s\n%-31s\n%-31s\n", "", "", "");
        }
        printf("missed VBlanks %d\n", missed);
        printf("capture bank   %c\n", captureInC ? 'C' : 'D');
        printf("DISPCAPCNT %08lX\n", (unsigned long)REG_DISPCAPCNT);
        frame++;
    }
}
