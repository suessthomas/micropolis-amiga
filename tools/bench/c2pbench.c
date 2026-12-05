/* What does drawing on a chipset screen cost? Opens a 640x512 chipset screen with a backdrop window, as the game does, and
 * times (E clock) the ways a 16x16 cell or a whole map view can reach the bitplanes:
 *   WriteChunkyPixels through the window (layers) and straight into the screen's bitmap, per cell, per row, whole view
 *   the blitter copying a cell from a tile bitmap (BltBitMapRastPort through the window, BltBitMap straight)
 *   our own c2p (src/amiga/c2p.h), 16 and 32 pixel widths, per cell, per pair of cells and whole view
 * and checks the c2p result pixel for pixel with ReadPixelArray8. Also: memory copy speeds (fast, chip).
 *
 * usage: c2pbench [depth 8|4] [interleaved 1|0]      e.g. c2pbench 8 1 >RAM:bench.txt
 * Build: make out/c2pbench (part of make all). See docs/en/chipset.md (German: docs/de). */
#include <stdio.h>
#include <stdlib.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include "c2p.h"

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *TimerBase;
static ULONG freq;
static ULONG now(void) { struct EClockVal e; freq = ReadEClock(&e); return e.ev_lo; }
static long us(ULONG t0) { return (long)((unsigned long long)(now() - t0) * 1000000ULL / freq); }

#define VW 496                                 /* the map view of the game at 640 pixels: 31 x 28 cells */
#define VH 448
#define VX 144
#define VY 27

static void c2p_check(struct RastPort *srp, int depth, const UBYTE *chunky)
{
    UBYTE *back = AllocVec(VW * (VH + 1), MEMF_ANY | MEMF_CLEAR);
    struct RastPort trp;
    long bad = 0;
    InitRastPort(&trp);
    trp.BitMap = AllocBitMap(VW, 1, depth, 0, NULL);
    if (!back || !trp.BitMap) { printf("check: no memory\n"); goto out; }
    ReadPixelArray8(srp, VX, VY, VX + VW - 1, VY + VH - 1, back, &trp);
    for (long i = 0; i < (long)VW * VH; i++) bad += back[i] != chunky[i];
    printf("  check: %ld wrong pixels of %ld\n", bad, (long)VW * VH);
out:
    if (trp.BitMap) { WaitBlit(); FreeBitMap(trp.BitMap); }
    if (back) FreeVec(back);
}

int main(int argc, char **argv)
{
    int depth = argc > 1 ? atoi(argv[1]) : 8, inter = argc > 2 ? atoi(argv[2]) : 1;
    struct timerequest tr;
    struct Screen *scr; struct Window *win; struct RastPort brp, *wrp; struct BitMap *atl;
    UBYTE *chunky, *fast, *fast2, *chip;
    ULONG t; long n;
    if (depth != 4 && depth != 8) depth = 8;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 40);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 40);
    if (!IntuitionBase || !GfxBase || OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&tr, 0)) return 20;
    TimerBase = tr.tr_node.io_Device;
    /* a chipset mode only: with a graphics card, BestModeID would also offer its modes (DIPF_IS_FOREIGN), and their bitmaps
     * have no bitplanes to write into */
    ULONG id = BestModeID(BIDTAG_NominalWidth, 640, BIDTAG_NominalHeight, 512, BIDTAG_Depth, depth,
                          BIDTAG_DIPFMustNotHave, DIPF_IS_FOREIGN, TAG_DONE);
    if (id == INVALID_ID) { printf("no chipset screen mode with %d planes (OCS/ECS have at most 4 in hires)\n", depth);
                            CloseDevice((struct IORequest *)&tr); return 5; }
    scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, depth, SA_Width, 640, SA_Height, 512, SA_Interleaved, inter,
                         SA_ShowTitle, TRUE, TAG_DONE);
    if (!scr) { printf("cannot open a 640x512 chipset screen with %d planes\n", depth); CloseDevice((struct IORequest *)&tr); return 10; }
    if (!(GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD)) {
        printf("mode 0x%08lx is no planar chipset screen, nothing measured\n", (unsigned long)id);
        CloseScreen(scr); CloseDevice((struct IORequest *)&tr); return 10;
    }
    win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, scr->BarHeight + 1, WA_Width, 640, WA_Height, 480,
                         WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_SimpleRefresh, TRUE, TAG_DONE);
    chunky = AllocVec(VW * VH, MEMF_ANY); fast = AllocVec(65536, MEMF_ANY); fast2 = AllocVec(65536, MEMF_ANY);
    chip = AllocVec(65536, MEMF_CHIP);
    atl = AllocBitMap(240, 1024, depth, BMF_MINPLANES | BMF_DISPLAYABLE, scr->RastPort.BitMap);
    if (!win || !chunky || !fast || !fast2 || !chip || !atl) { printf("no memory\n"); return 10; }
    for (long i = 0; i < (long)VW * VH; i++) chunky[i] = (UBYTE)((i * 7 + i / VW) & ((1 << depth) - 1));
    InitRastPort(&brp); brp.BitMap = scr->RastPort.BitMap;       /* the screen's bitmap without layers */
    wrp = win->RPort;
    printf("mode 0x%08lx, %d planes, interleaved %ld, %s, CPU %s\n", (unsigned long)id, depth,
           (long)((GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_INTERLEAVED) != 0),
           (GfxBase->ChipRevBits0 & GFXF_AA_ALICE) ? "AGA" : "OCS/ECS",
           (SysBase->AttnFlags & 0x80) ? "68060" : (SysBase->AttnFlags & AFF_68040) ? "68040" : (SysBase->AttnFlags & AFF_68030) ? "68030" :
           (SysBase->AttnFlags & AFF_68020) ? "68020" : "68000");
    printf("(us per 16x16 cell)\n");

    t = now(); for (n = 0; n < 200; n++) WriteChunkyPixels(wrp, VX + (n % 31) * 16, 16 + (n / 31) * 16, VX + (n % 31) * 16 + 15, 16 + (n / 31) * 16 + 15, chunky, VW);
    printf("WriteChunkyPixels window, 1 cell:   %5ld\n", us(t) / 200);
    t = now(); for (n = 0; n < 200; n++) WriteChunkyPixels(&brp, VX + (n % 31) * 16, VY + (n / 31) * 16, VX + (n % 31) * 16 + 15, VY + (n / 31) * 16 + 15, chunky, VW);
    printf("WriteChunkyPixels bitmap, 1 cell:   %5ld\n", us(t) / 200);
    t = now(); for (n = 0; n < 28; n++) WriteChunkyPixels(wrp, VX, 16 + n * 16, VX + VW - 1, 16 + n * 16 + 15, chunky, VW);
    printf("WriteChunkyPixels window, row:      %5ld\n", us(t) / (28 * 31));
    t = now(); WriteChunkyPixels(wrp, VX, 16, VX + VW - 1, 16 + VH - 1, chunky, VW);
    printf("WriteChunkyPixels window, view:     %5ld\n", us(t) / (28 * 31));
    t = now(); for (n = 0; n < 200; n++) BltBitMapRastPort(atl, (n % 15) * 16, (n % 64) * 16, wrp, VX + (n % 31) * 16, 16 + (n / 31) * 16, 16, 16, 0xC0);
    WaitBlit();
    printf("blitter window, 1 cell:             %5ld\n", us(t) / 200);
    t = now(); for (n = 0; n < 200; n++) BltBitMap(atl, (n % 15) * 16, (n % 64) * 16, brp.BitMap, VX + (n % 31) * 16, VY + (n / 31) * 16, 16, 16, 0xC0, 0xff, NULL);
    WaitBlit();
    printf("blitter bitmap, 1 cell:             %5ld\n", us(t) / 200);
    WaitBlit();
    for (int wide = 0; wide < 2; wide++) {
        c2p_wide = wide;
        printf("own c2p, %d pixels:\n", wide ? 32 : 16);
        t = now(); for (n = 0; n < 200; n++) c2p16(brp.BitMap, depth, chunky + (n / 31) * 16 * VW + (n % 31) * 16, VW, VX + (n % 31) * 16, VY + (n / 31) * 16, 16, 16, NULL);
        printf("  1 cell:                           %5ld\n", us(t) / 200);
        t = now(); for (n = 0; n < 100; n++) c2p16(brp.BitMap, depth, chunky + (n / 15) * 16 * VW + (n % 15) * 32, VW, VX + 16 + (n % 15) * 32, VY + (n / 15) * 16, 32, 16, NULL);
        printf("  2 cells side by side:             %5ld\n", us(t) / 200);
        t = now(); c2p16(brp.BitMap, depth, chunky, VW, VX, VY, VW, VH, NULL);
        printf("  view:                             %5ld\n", us(t) / (28 * 31));
        c2p_check(&brp, depth, chunky);
    }
    t = now(); for (n = 0; n < 8; n++) CopyMemQuick(fast, fast2, 65536);
    printf("copy fast -> fast:  %6ld KB/s\n", 512L * 1000 / (us(t) / 1000 + 1));
    t = now(); for (n = 0; n < 8; n++) CopyMemQuick(fast, chip, 65536);
    printf("copy fast -> chip:  %6ld KB/s\n", 512L * 1000 / (us(t) / 1000 + 1));
    t = now(); for (n = 0; n < 8; n++) CopyMemQuick(chip, fast, 65536);
    printf("copy chip -> fast:  %6ld KB/s\n", 512L * 1000 / (us(t) / 1000 + 1));

    WaitBlit(); FreeBitMap(atl); CloseWindow(win); CloseScreen(scr);
    FreeVec(chunky); FreeVec(fast); FreeVec(fast2); FreeVec(chip);
    CloseDevice((struct IORequest *)&tr);
    CloseLibrary((struct Library *)GfxBase); CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
