/* Chunky to planar for chipset screens (OCS/ECS/AGA): 32 pixels at a time (one long per bitplane), 16 at the edges.
 * graphics.library's WriteChunkyPixels() takes about 750 us for a 16x16 cell on a 68030 at 25 MHz (AGA, 8 planes), this about
 * a third of that. It writes straight into the bitmap, so the caller must make sure the area is visible (see c2p_layer in
 * main.c) and the blitter is not working on it. x and w must be multiples of 16; interleaved bitmaps work as they are (Planes[]
 * and BytesPerRow already describe them). lut != NULL: every pixel goes through it first (16 colour screens). */
#ifndef C2P_H
#define C2P_H
#include <exec/types.h>
#include <graphics/gfx.h>

/* One merge step of the classic chunky-to-planar network: exchange the bits of a (shifted down by s) and b selected by m. */
#define C2P_M(a, b, s, m) do { ULONG t_ = (((a) >> (s)) ^ (b)) & (m); (b) ^= t_; (a) ^= t_ << (s); } while (0)

static inline __attribute__((always_inline)) ULONG c2p_lut4(const UBYTE *s, const UBYTE *lut)
{
    return ((ULONG)lut[s[0]] << 24) | ((ULONG)lut[s[1]] << 16) | ((ULONG)lut[s[2]] << 8) | lut[s[3]];
}

static inline __attribute__((always_inline)) ULONG c2p_ld(const UBYTE *s, const UBYTE *lut) { return lut ? c2p_lut4(s, lut) : *(const ULONG *)s; }

/* 16 pixels: a = p0..p3, b = p4..p7, c = p8..p11, d = p12..p15. Ten merges (found by a search, checked against the plain bit
 * by bit result): afterwards a = plane 7 | plane 3, b = 5 | 1, c = 6 | 2, d = 4 | 0 (high | low word). One word per plane. */
static inline __attribute__((always_inline)) void c2p_g16(const UBYTE *s, const UBYTE *lut, UBYTE *const *pl, ULONG o, int depth)
{
    ULONG a = c2p_ld(s, lut), b = c2p_ld(s + 4, lut), c = c2p_ld(s + 8, lut), d = c2p_ld(s + 12, lut);
    C2P_M(c, a, 8, 0x00ff00ffUL);  C2P_M(d, b, 8, 0x00ff00ffUL);
    C2P_M(b, a, 4, 0x0f0f0f0fUL);  C2P_M(d, c, 4, 0x0f0f0f0fUL);
    C2P_M(b, a, 16, 0x0000ffffUL); C2P_M(d, c, 16, 0x0000ffffUL);
    C2P_M(b, a, 2, 0x33333333UL);  C2P_M(d, c, 2, 0x33333333UL);
    C2P_M(c, a, 1, 0x55555555UL);  C2P_M(d, b, 1, 0x55555555UL);
    if (depth > 4) {
        *(UWORD *)(pl[7] + o) = (UWORD)(a >> 16); *(UWORD *)(pl[6] + o) = (UWORD)(c >> 16);
        *(UWORD *)(pl[5] + o) = (UWORD)(b >> 16); *(UWORD *)(pl[4] + o) = (UWORD)(d >> 16);
    }
    *(UWORD *)(pl[3] + o) = (UWORD)a; *(UWORD *)(pl[2] + o) = (UWORD)c;
    *(UWORD *)(pl[1] + o) = (UWORD)b; *(UWORD *)(pl[0] + o) = (UWORD)d;
}

/* 32 pixels in eight longs, the classic order of 5 stages x 4 merges (16, 8, 4, 2, 1; also found by the search): afterwards
 * every long is one whole plane (l0 = plane 7, l1 = 3, l2 = 6, l3 = 2, l4 = 5, l5 = 1, l6 = 4, l7 = 0). Half the writes of
 * two 16 pixel groups, and o must be a multiple of 4 (the chip bus takes a long in one access). */
static inline __attribute__((always_inline)) void c2p_g32(const UBYTE *s, const UBYTE *lut, UBYTE *const *pl, ULONG o, int depth)
{
    ULONG l0 = c2p_ld(s, lut), l1 = c2p_ld(s + 4, lut), l2 = c2p_ld(s + 8, lut), l3 = c2p_ld(s + 12, lut);
    ULONG l4 = c2p_ld(s + 16, lut), l5 = c2p_ld(s + 20, lut), l6 = c2p_ld(s + 24, lut), l7 = c2p_ld(s + 28, lut);
    C2P_M(l4, l0, 16, 0x0000ffffUL); C2P_M(l5, l1, 16, 0x0000ffffUL); C2P_M(l6, l2, 16, 0x0000ffffUL); C2P_M(l7, l3, 16, 0x0000ffffUL);
    C2P_M(l2, l0, 8, 0x00ff00ffUL);  C2P_M(l3, l1, 8, 0x00ff00ffUL);  C2P_M(l6, l4, 8, 0x00ff00ffUL);  C2P_M(l7, l5, 8, 0x00ff00ffUL);
    C2P_M(l1, l0, 4, 0x0f0f0f0fUL);  C2P_M(l3, l2, 4, 0x0f0f0f0fUL);  C2P_M(l5, l4, 4, 0x0f0f0f0fUL);  C2P_M(l7, l6, 4, 0x0f0f0f0fUL);
    C2P_M(l4, l0, 2, 0x33333333UL);  C2P_M(l5, l1, 2, 0x33333333UL);  C2P_M(l6, l2, 2, 0x33333333UL);  C2P_M(l7, l3, 2, 0x33333333UL);
    C2P_M(l2, l0, 1, 0x55555555UL);  C2P_M(l3, l1, 1, 0x55555555UL);  C2P_M(l6, l4, 1, 0x55555555UL);  C2P_M(l7, l5, 1, 0x55555555UL);
    if (depth > 4) {
        *(ULONG *)(pl[7] + o) = l0; *(ULONG *)(pl[6] + o) = l2; *(ULONG *)(pl[5] + o) = l4; *(ULONG *)(pl[4] + o) = l6;
    }
    *(ULONG *)(pl[3] + o) = l1; *(ULONG *)(pl[2] + o) = l3; *(ULONG *)(pl[1] + o) = l5; *(ULONG *)(pl[0] + o) = l7;
}

static inline __attribute__((always_inline)) void c2p_rows(struct BitMap *bm, int depth, const UBYTE *src, int stride, int x, int y, int w, int h, const UBYTE *lut, int wide)
{
    ULONG bpr = bm->BytesPerRow;
    ULONG off0 = (ULONG)y * bpr + (x >> 3);
    UBYTE *pl[8];
    int head = (x & 16) != 0, longs = wide && (bpr & 3) == 0;      /* head: a first 16 pixels when x is not on a long */
    for (int p = 0; p < 8; p++) {
        pl[p] = p < depth ? bm->Planes[p] + off0 : NULL;
        if (p < depth && ((ULONG)bm->Planes[p] & 3)) longs = 0;      /* a plane not on a long address: words only */
    }
    if (!longs) head = 0;
    for (ULONG ro = 0; h > 0; h--, src += stride, ro += bpr) {
        const UBYTE *s = src;
        ULONG o = ro;
        int col = 0;
        if (head && w >= 16) { c2p_g16(s, lut, pl, o, depth); col = 16; s += 16; o += 2; }
        if (longs) for (; col + 32 <= w; col += 32, s += 32, o += 4) c2p_g32(s, lut, pl, o, depth);
        for (; col < w; col += 16, s += 16, o += 2) c2p_g16(s, lut, pl, o, depth);
    }
}

/* 16 or 32 pixels per step. 16 is the default: on the 68020/030 it is clearly faster (the 32 pixel network needs more
 * registers than the 68k has, GCC keeps some on the stack; real A500 68030/40: 409 against 484 us per cell; WinUAE A3000
 * with a 32 bit chip bus: 138 against 400 us per cell in large areas), and on the real A2000 68060 both are about equal.
 * On a 68040/060 BLIT=auto measures both (main.c, auto_kinds); the tooltype C2P=16 / C2P=32 fixes it. */
static int c2p_wide;

/* The inner loops once for each case, so that lut, depth and the width are constants there (no tests per pixel), and each
 * in a function of its own: in one function together, the register use of the 32 pixel loop spoiled the 16 pixel loop
 * (68030: 427 instead of 272 us per cell). */
#define C2P_VARIANT(name, d, l, wd) \
    static __attribute__((noinline)) void name(struct BitMap *bm, const UBYTE *src, int stride, int x, int y, int w, int h, const UBYTE *lut) \
    { c2p_rows(bm, d, src, stride, x, y, w, h, l, wd); }
C2P_VARIANT(c2p_8_16, 8, NULL, 0)
C2P_VARIANT(c2p_4_16, 4, NULL, 0)
C2P_VARIANT(c2p_lut_16, 4, lut, 0)
C2P_VARIANT(c2p_8_32, 8, NULL, 1)
C2P_VARIANT(c2p_4_32, 4, NULL, 1)
C2P_VARIANT(c2p_lut_32, 4, lut, 1)

static void c2p16(struct BitMap *bm, int depth, const UBYTE *src, int stride, int x, int y, int w, int h, const UBYTE *lut)
{
    if (lut) (c2p_wide ? c2p_lut_32 : c2p_lut_16)(bm, src, stride, x, y, w, h, lut);      /* 16 colours: always 4 planes */
    else if (depth == 8) (c2p_wide ? c2p_8_32 : c2p_8_16)(bm, src, stride, x, y, w, h, NULL);
    else (c2p_wide ? c2p_4_32 : c2p_4_16)(bm, src, stride, x, y, w, h, NULL);
}
#endif
