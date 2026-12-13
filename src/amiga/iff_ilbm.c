/* Writing IFF ILBM pictures: FORM ILBM with BMHD, CMAP, CAMG and a BODY packed with ByteRun1 (the usual compression;
 * Deluxe Paint, Personal Paint, MultiView and every other IFF reader take it). Plain C with stdio, so it also builds on
 * the host for tests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iff_ilbm.h"

static void be32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void be16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }

/* one row of one plane, ByteRun1: n >= 0 means n + 1 literal bytes follow, -n (1..127) means the next byte n + 1 times */
static long byterun1(const unsigned char *src, int n, unsigned char *out)
{
    long o = 0;
    int i = 0;
    while (i < n) {
        int run = 1;
        while (i + run < n && run < 128 && src[i + run] == src[i]) run++;
        if (run >= 3) {                                     /* a repeat pays from 3 bytes on */
            out[o++] = (unsigned char)(257 - run); out[o++] = src[i]; i += run;
        } else {                                            /* literals up to the next run of 3 */
            int s = i, len = 0;
            while (i < n && len < 128) {
                if (i + 2 < n && src[i] == src[i + 1] && src[i] == src[i + 2]) break;
                i++; len++;
            }
            out[o++] = (unsigned char)(len - 1);
            memcpy(out + o, src + s, len); o += len;
        }
    }
    return o;
}

int ilbm_write(const char *path, const unsigned char *chunky, int w, int h, int depth, const unsigned char *cmap, int ncol,
               unsigned long camg)
{
    int rb = (w + 15) / 16 * 2, ok;
    long body = 0, cap = (long)h * depth * (rb + rb / 128 + 2), cmapsz = 3L * ncol, form;
    unsigned char *bp, *row, hd[64];
    FILE *f;
    if (!(bp = malloc(cap + rb))) return 0;
    row = bp + cap;
    for (int y = 0; y < h; y++)
        for (int p = 0; p < depth; p++) {                   /* the rows of the planes one after another, as ILBM wants */
            const unsigned char *c = chunky + (long)y * w;
            memset(row, 0, rb);
            for (int x = 0; x < w; x++) if ((c[x] >> p) & 1) row[x >> 3] |= (unsigned char)(0x80 >> (x & 7));
            body += byterun1(row, rb, bp + body);
        }
    form = 4 + (8 + 20) + (8 + cmapsz + (cmapsz & 1)) + (camg ? 8 + 4 : 0) + (8 + body + (body & 1));
    if (!(f = fopen(path, "wb"))) { free(bp); return 0; }
    memcpy(hd, "FORM", 4); be32(hd + 4, form); memcpy(hd + 8, "ILBM", 4);
    memcpy(hd + 12, "BMHD", 4); be32(hd + 16, 20);
    be16(hd + 20, w); be16(hd + 22, h); be16(hd + 24, 0); be16(hd + 26, 0);
    hd[28] = (unsigned char)depth; hd[29] = 0; hd[30] = 1; hd[31] = 0;      /* no mask, ByteRun1 */
    be16(hd + 32, 0);                                       /* transparent colour */
    hd[34] = 10; hd[35] = 11;                               /* pixel aspect of a PAL HiRes interlaced screen */
    be16(hd + 36, w); be16(hd + 38, h);                     /* page size */
    ok = fwrite(hd, 1, 40, f) == 40;
    memcpy(hd, "CMAP", 4); be32(hd + 4, cmapsz);
    ok = ok && fwrite(hd, 1, 8, f) == 8 && fwrite(cmap, 1, cmapsz, f) == (size_t)cmapsz && (!(cmapsz & 1) || fputc(0, f) != EOF);
    if (camg) { memcpy(hd, "CAMG", 4); be32(hd + 4, 4); be32(hd + 8, camg); ok = ok && fwrite(hd, 1, 12, f) == 12; }
    memcpy(hd, "BODY", 4); be32(hd + 4, body);
    ok = ok && fwrite(hd, 1, 8, f) == 8 && fwrite(bp, 1, body, f) == (size_t)body && (!(body & 1) || fputc(0, f) != EOF);
    ok = fclose(f) == 0 && ok;
    free(bp);
    if (!ok) remove(path);
    return ok;
}
