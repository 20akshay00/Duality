// Dual-screen 3D probe, "no swap" (3D-15, docs/3d-plan.md). Raw libnds, no engine.
//
// The 3D engine renders the top scene on even frames and the bottom scene on odd frames.
// Neither 2D engine changes screens (no lcdMainOnTop/Bottom flipping):
//   top (main engine):   even frames BG0 shows the 3D live and it is captured into bank B;
//                        odd frames BG0 is hidden and BG2 shows bank B as a 16-bit bitmap.
//   bottom (sub engine): odd frames capture the 3D into bank C (the CPU's). Every frame an
//                        HBlank DMA copies the next line of C into a one-line buffer in bank I,
//                        and sub BG2 repeats that one row on every line (its PD is 0).
// Both screens keep a text layer that changes every frame (2D at 60 fps), above the 3D.
//
// Banks: A textures, B capture/main BG bitmap (0x06020000), C capture (LCDC), D sub sprites,
// E main BG (64 KB: the top console), H + I sub BG (the bottom console in H, the line in I).
//
// What to look for: each screen shows its own shape (top red/green square, bottom blue/yellow
// triangle), no flicker, no shapes swapping screens, both counters running smoothly.
// A: the DMA reads line n+1 at line n's HBlank (default) or line n (shows the one-line lag).
// The counters print the raw values the design depends on.

#include <nds.h>
#include <stdio.h>

#define LINE_BYTES 512                // one 256-pixel row of 16-bit pixels
#define LINE_ROW 20                   // which row of the sub BG2 bitmap is the line buffer
#define SUB_LINE_BUFFER ((u16 *)(0x06208000 + LINE_ROW * LINE_BYTES)) // in bank I
#define DMA_CHANNEL 2

enum { SCENE_TOP = 0, SCENE_BOTTOM = 1 };

static PrintConsole topConsole;
static PrintConsole bottomConsole;
static bool readAhead = true;         // DMA source starts at line 1 (else line 0)
static volatile int vblanks = 0;

static void countVBlank(void)
{
    vblanks++;
}

static void drawTop(int frame)
{
    glPushMatrix();
    glTranslatef32(-inttof32(1) / 2, 0, -inttof32(3));
    glRotateZi(frame * 64);
    glRotateYi(frame * 40);
    glBegin(GL_QUADS);
    glColor3b(255, 40, 40);  glVertex3v16(-floattov16(0.8f), -floattov16(0.8f), 0);
    glColor3b(255, 40, 40);  glVertex3v16( floattov16(0.8f), -floattov16(0.8f), 0);
    glColor3b(40, 255, 40);  glVertex3v16( floattov16(0.8f),  floattov16(0.8f), 0);
    glColor3b(40, 255, 40);  glVertex3v16(-floattov16(0.8f),  floattov16(0.8f), 0);
    glEnd();
    glPopMatrix(1);
}

static void drawBottom(int frame)
{
    glPushMatrix();
    glTranslatef32(inttof32(1) / 2, 0, -inttof32(3));
    glRotateZi(-frame * 48);
    glBegin(GL_TRIANGLES);
    glColor3b(40, 80, 255);  glVertex3v16(0, floattov16(1.0f), 0);
    glColor3b(255, 255, 40); glVertex3v16(-floattov16(0.9f), -floattov16(0.7f), 0);
    glColor3b(40, 80, 255);  glVertex3v16( floattov16(0.9f), -floattov16(0.7f), 0);
    glEnd();
    glPopMatrix(1);
}

// Run during VBlank, for the frame about to be displayed, which renders `scene`.
static void setUpFrame(int scene)
{
    if (scene == SCENE_TOP)
    {
        vramSetBankB(VRAM_B_LCD);
        REG_DISPCNT = MODE_5_2D | ENABLE_3D | DISPLAY_BG0_ACTIVE | DISPLAY_BG1_ACTIVE;
        REG_DISPCAPCNT = DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(DCAP_BANK_VRAM_B)
                       | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) | DCAP_ENABLE;
    }
    else
    {
        vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
        REG_DISPCNT = MODE_5_2D | ENABLE_3D | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE; // BG0 hidden (MODE_5_3D would show it)
        REG_DISPCAPCNT = DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(DCAP_BANK_VRAM_C)
                       | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) | DCAP_ENABLE;
    }

    // The bottom screen's line 0 has no HBlank before it: copy it now, then let the DMA
    // feed lines 1..191 (line n+1 at line n's HBlank).
    dmaStopSafe(DMA_CHANNEL);
    const u16 *capture = VRAM_C;
    for (int i = 0; i < LINE_BYTES / 2; i++)
        SUB_LINE_BUFFER[i] = capture[i];
    const u16 *source = readAhead ? capture + LINE_BYTES / 2 : capture;
    dmaSetParams(DMA_CHANNEL, source, SUB_LINE_BUFFER,
                 DMA_COPY_WORDS | (LINE_BYTES / 4) | DMA_START_HBL | DMA_REPEAT
                 | DMA_SRC_INC | DMA_DST_RESET);
}

int main(void)
{
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_LCD);
    vramSetBankC(VRAM_C_LCD);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankF(VRAM_F_LCD);
    vramSetBankG(VRAM_G_TEX_PALETTE);
    vramSetBankH(VRAM_H_SUB_BG);
    vramSetBankI(VRAM_I_SUB_BG_0x06208000);

    // Clear both capture banks (transparent black) so the first frames show nothing stale.
    dmaFillWords(0, VRAM_B, 128 * 1024);
    dmaFillWords(0, VRAM_C, 128 * 1024);

    lcdMainOnTop();
    videoSetMode(MODE_5_3D | DISPLAY_BG0_ACTIVE | DISPLAY_BG1_ACTIVE);
    videoSetModeSub(MODE_5_2D | DISPLAY_BG0_ACTIVE | DISPLAY_BG2_ACTIVE);

    // Top: console on BG1 (bank E), 3D on BG0, bitmap on BG2 from bank B; text above both.
    consoleInit(&topConsole, 1, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    REG_BG0CNT = BG_PRIORITY(1);
    REG_BG1CNT = (REG_BG1CNT & ~3) | BG_PRIORITY(0);
    REG_BG2CNT = BG_BMP16_256x256 | BG_BMP_BASE(8) | BG_PRIORITY(1); // 8 * 16 KB = 0x20000
    REG_BG2PA = 1 << 8; REG_BG2PB = 0; REG_BG2PC = 0; REG_BG2PD = 1 << 8;
    REG_BG2X = 0; REG_BG2Y = 0;

    // Bottom: console on BG0 (bank H), line bitmap on BG2 from bank I.
    consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 15, 0, false, true);
    REG_BG0CNT_SUB = (REG_BG0CNT_SUB & ~3) | BG_PRIORITY(0);
    REG_BG2CNT_SUB = BG_BMP16_256x256 | BG_BMP_BASE(2) | BG_PRIORITY(1); // 0x8000: bank I
    REG_BG2PA_SUB = 1 << 8; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0;
    REG_BG2PD_SUB = 0;                 // every screen line reads the same bitmap row
    REG_BG2X_SUB = 0; REG_BG2Y_SUB = LINE_ROW << 8;

    BG_PALETTE[0] = RGB15(4, 4, 6);    // backdrops: show through where the 3D is transparent
    BG_PALETTE_SUB[0] = RGB15(6, 4, 4);

    glInit();
    glClearColor(0, 0, 0, 0);          // alpha 0: empty 3D pixels are transparent, captured too
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60, 256.0f / 192.0f, 0.1f, 40);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE);

    int frame = 0;
    int sent = -1;                     // the scene flushed last loop: it renders this frame
    int missed = 0;                    // VBlanks the loop slept through (would swap the scenes)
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
        if (keysDown() & KEY_A)
            readAhead = !readAhead;

        int next = sent == SCENE_TOP ? SCENE_BOTTOM : SCENE_TOP;
        glLoadIdentity();
        if (next == SCENE_TOP)
            drawTop(frame);
        else
            drawBottom(frame);
        glFlush(0);
        sent = next;

        consoleSelect(&topConsole);
        printf("\x1b[0;0HTOP   (main engine)\n2D frame %6d\n", frame);
        printf("\x1b[%d;0H ", 4 + ((frame - 1) & 15));
        printf("\x1b[%d;0H*", 4 + (frame & 15));
        printf("\x1b[22;0Hmissed VBlanks %d", missed);
        consoleSelect(&bottomConsole);
        printf("\x1b[0;0HBOTTOM (sub engine)\n2D frame %6d\n", frame);
        printf("\x1b[%d;31H ", 4 + ((frame - 1) & 15));
        printf("\x1b[%d;31H*", 4 + (frame & 15));
        printf("\x1b[22;0HA: DMA reads line %s ", readAhead ? "n+1" : "n  ");
        frame++;
    }
}
