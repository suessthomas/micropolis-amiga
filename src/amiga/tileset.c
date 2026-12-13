/* Graphics sets of the original Amiga SimCity: import from the "SimCity Graphics Set" disks and loading (see tileset.h).
 *
 * The files on the disks (file1.dat .. file3.dat: one set each; clas1.dat: the original graphics of the game):
 *   0   4 bytes  tag: "GSET" a set, "CLAS" the original ("OrigPart1.SimData" = the tiles, "OrigPart2.objs" = not tiles)
 *   4  32 bytes  name, e.g. "Moon Colony.SimData"
 *  36   4 bytes  packed size, 40: unpacked size (big endian)
 *  44            the data: every byte XORed with the key below (byte n with key[n % 5]), then LZSS as in Okumura's
 *                LZSS.C (4096 byte ring filled with spaces, start at 4078, a flag byte per 8 items, bit 1 = a literal byte,
 *                bit 0 = two bytes: position (12 bits) and length - 3 (4 bits))
 * Unpacked, a set starts with the texts of the game (in fixed places), then the palette at 0x1fb1: 32 colours as 12 bit
 * Amiga words 0RGB, the screen runs in Extra Half-Brite (colours 32..63 = the same at half brightness); then from 0x1ff1
 * the 960 tiles in the order of the tile numbers (the same as Micropolis): 8 x 8 pixels, 6 bitplanes one after the other,
 * 8 bytes each = 48 bytes per tile.
 *
 * After the tiles come the moving objects (plane, helicopter, explosion, monster, ship, tornado, train) at fixed places, the
 * same in every set (see obj_gset): a table of Intuition Image structures (20 bytes each: LeftEdge, TopEdge, Width, Height,
 * Depth, ImageData pointer, PlanePick, PlaneOnOff, NextImage), then the pictures. The pointers are addresses in the memory
 * of the old game, only their order counts: picture k of a group starts at the end of its table + (rank of its pointer
 * among the different pointers of the group) x (the step of the group). A picture: 6 bitplanes and a mask plane, one after
 * the other, (Width + 15) / 16 * 2 bytes per row. The pictures are in the order of the Micropolis frames. The original
 * graphics have plane, helicopter and explosion in clas1.dat ("OrigPart1"), ship, tornado and train in clas2.dat
 * ("OrigPart2.objs"), and no monster.
 *
 * Our file PROGDIR:gfx/<name>.mts: "MTS2" ("MTS1": without objects, from earlier versions), the name (32 bytes), 64 colours
 * R,G,B, 960 tiles of 8 x 8 colour numbers 0..63 (61668 bytes up to here); then the objects: the number of pictures (2 bytes),
 * per picture its type (Micropolis numbering: 1 train .. 7 explosion; TS_ICONS: a tool icon), its number in the group,
 * width, height (1 byte each) and width x height colour numbers, 255 = transparent.
 * "MTS3": a set painted on the tile template (see the end of this file): the same, but the tiles 16 x 16 (245988 bytes up
 * to the objects; there are none yet, the count is 0). "MTSE": the same, painted with 16 colours for ECS screens (the
 * 16 colour screen then takes its colours as they are); with an MTS3 of the same name it is the ECS half of a pair.
 *
 * The tool icons: 14 pictures of 22 x 20 pixels (bulldozer, road, rail, power line, park, residential, commercial,
 * industrial, fire, police, power plant, stadium, airport, seaport) behind an Image table (0x1df81 in a set, 0x3290 in
 * clas2.dat), 6 bitplanes without a mask, in the order of the pointers, each in a place of 22 x 20 x 6 bits. Imported 1.5 times as
 * large (33 x 30): every new pixel the average of the old ones it covers, then the nearest of the 64 colours. Icon 14 is
 * made here for the nuclear power plant: the frame of the power plant icon around the set's nuclear plant (its tiles). */
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "tileset.h"

#define NTILES 960
#define SD_PAL 0x1fb1
#define SD_TILES 0x1ff1
#define SD_NEED (SD_TILES + NTILES * 48L)
#define MTS_SIZE (4 + 32 + TS_COLORS * 3 + NTILES * 64L)
#define MTS3_SIZE (4 + 32 + TS_COLORS * 3 + NTILES * 256L)

struct objgrp { UBYTE type, count; UWORD stride; long table; };
static const struct objgrp obj_gset[] = {                         /* in every set file */
    { 3, 11, 784, 0xdff1 }, { 2, 8, 728, 0x1027d }, { 7, 13, 784, 0x119dd }, { 5, 16, 1680, 0x142b1 },
    { 4, 8, 812, 0x1acf1 }, { 6, 4, 1064, 0x1c6f1 }, { 1, 8, 224, 0x1d7e1 }, { 0, 0, 0, 0 } };
static const struct objgrp obj_orig1[] = { { 3, 11, 784, 0xdff1 }, { 2, 8, 728, 0x1027d }, { 7, 13, 784, 0x119dd }, { 0, 0, 0, 0 } };
#define ICONS_GSET 0x1df81
#define ICONS_ORIG2 0x3290
static const struct objgrp obj_orig2[] = { { 4, 8, 812, 0 }, { 6, 4, 1064, 0x1a00 }, { 1, 8, 224, 0x2af0 }, { 0, 0, 0, 0 } };

void app_log(const char *msg);                                         /* main.c: the DEBUG log */

/* DEBUG log: how long each step of the import took (ms since the last call; what = NULL only starts the clock) */
static void tlog(const char *what, const char *file)
{
    static struct timeval t0;
    struct timeval t;
    char b[120];
    gettimeofday(&t, NULL);
    if (what) {
        snprintf(b, sizeof b, "import: %-10s %6ld ms  %s", what, (long)((t.tv_sec - t0.tv_sec) * 1000L + (t.tv_usec - t0.tv_usec) / 1000), file ? file : "");
        app_log(b);
    }
    t0 = t;
}

/* a set: its name, its file, and the file of its ECS version (MTSE, painted for 16 colour screens) if it has one; a set of
 * only an ECS version has file[] empty. Two files with the same name are one set (a modder's pair). */
static struct { char name[33]; char file[32], file16[32]; } sets[TS_MAX];
static int nsets;
int tileset_prefer16;                                                 /* main.c: 1 on a 16 colour screen (the ECS version then) */
static int loaded16;                                                  /* the set loaded last is an ECS version */

int tileset_count(void) { return nsets; }
const char *tileset_name(int i) { return i >= 0 && i < nsets ? sets[i].name : ""; }
const char *tileset_file(int i) { return i >= 0 && i < nsets ? (sets[i].file[0] ? sets[i].file : sets[i].file16) : ""; }
int tileset_loaded_ecs(void) { return loaded16; }
int tileset_is_pair(int i) { return i >= 0 && i < nsets && sets[i].file[0] && sets[i].file16[0]; }

int tileset_delete(int i)                                             /* removes the file(s) of set i (both of a pair); how many */
{
    char path[80];
    int n = 0;
    if (i < 0 || i >= nsets) return 0;
    if (sets[i].file[0]) { snprintf(path, sizeof path, "PROGDIR:gfx/%s.mts", sets[i].file); n += DeleteFile((CONST_STRPTR)path) != 0; }
    if (sets[i].file16[0]) { snprintf(path, sizeof path, "PROGDIR:gfx/%s.mts", sets[i].file16); n += DeleteFile((CONST_STRPTR)path) != 0; }
    return n;
}
int tileset_find(const char *file)
{
    if (!file[0]) return -1;                                          /* "": Micropolis (an empty file16 must not match) */
    for (int i = 0; i < nsets; i++) if (!strcasecmp(sets[i].file, file) || !strcasecmp(sets[i].file16, file)) return i;
    return -1;
}

static UBYTE *read_all(const char *path, long *len)          /* the whole file, NULL if it cannot be read */
{
    BPTR f = Open((CONST_STRPTR)path, MODE_OLDFILE);
    UBYTE *buf = NULL;
    long n;
    if (!f) return NULL;
    Seek(f, 0, OFFSET_END); n = Seek(f, 0, OFFSET_BEGINNING);
    if (n > 0 && n < 600000L && (buf = AllocVec(n, MEMF_ANY)) && Read(f, buf, n) != n) { FreeVec(buf); buf = NULL; }
    Close(f);
    if (buf) *len = n;
    return buf;
}

int tileset_scan(void)
{
    BPTR lock = Lock((CONST_STRPTR)"PROGDIR:gfx", ACCESS_READ);
    struct FileInfoBlock *fib;
    nsets = 0;
    if (!lock) return 0;
    if ((fib = AllocDosObject(DOS_FIB, NULL))) {
        if (Examine(lock, fib)) while (nsets < TS_MAX && ExNext(lock, fib)) {
            char path[140], head[36];
            int l = strlen((char *)fib->fib_FileName);
            BPTR f;
            if (fib->fib_DirEntryType > 0 || l < 5 || l > 35 || strcasecmp((char *)fib->fib_FileName + l - 4, ".mts") || fib->fib_Size < MTS_SIZE) continue;
            snprintf(path, sizeof path, "PROGDIR:gfx/%s", fib->fib_FileName);
            if (!(f = Open((CONST_STRPTR)path, MODE_OLDFILE))) continue;
            if (Read(f, head, 36) == 36 && (!memcmp(head, "MTS1", 4) || !memcmp(head, "MTS2", 4) ||
                ((!memcmp(head, "MTS3", 4) || !memcmp(head, "MTSE", 4)) && fib->fib_Size >= MTS3_SIZE))) {
                int e = !memcmp(head, "MTSE", 4), k;
                char nm[33];
                memcpy(nm, head + 4, 32); nm[32] = 0;
                for (k = 0; k < nsets; k++) if (!strcasecmp(sets[k].name, nm) && !(e ? sets[k].file16 : sets[k].file)[0]) break;
                if (k == nsets) { memset(&sets[k], 0, sizeof sets[k]); strcpy(sets[k].name, nm); nsets++; }   /* a new set, else the other half of a pair */
                snprintf(e ? sets[k].file16 : sets[k].file, sizeof sets[k].file, "%.*s", l - 4, (char *)fib->fib_FileName);
            }
            Close(f);
        }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(lock);
    for (int i = 1; i < nsets; i++)                                 /* by name */
        for (int j = i; j > 0 && strcasecmp(sets[j - 1].name, sets[j].name) > 0; j--) {
            char t[sizeof sets[0]]; memcpy(t, &sets[j], sizeof t); memcpy(&sets[j], &sets[j - 1], sizeof t); memcpy(&sets[j - 1], t, sizeof t);
        }
    return nsets;
}

/* icons 15..17 for query, chalk and eraser, which the sets do not have, in the style of the set: the frame of its power
 * plant icon (10, 33 x 30), inside per row the most common colour of the insides of all its icons (sky, horizon, ground),
 * on it our symbol (res/setglyphs.bin, see tools/convert_assets.py) in the nearest of the set's 64 colours with a shadow in
 * its darkest colour. out: 3 x 33 x 30 colour numbers; returns how many were made (0 or 3). */
#define SG_W 33
#define SG_H 30
static int set_glyph_icons(const UBYTE *d, long len, const UBYTE *gl, long gllen, UBYTE *out)
{
    const UBYTE *p = d + MTS_SIZE + 2, *pal = d + 36, *icon[14] = { 0 };
    int n = (d[MTS_SIZE] << 8) | d[MTS_SIZE + 1], dark = 0, made = 0;
    UBYTE row[SG_H];
    if (!gl || gllen < 1) return 0;
    for (int i = 0; i < n; i++) {
        if (p[0] == TS_ICONS && p[1] < 14 && p[2] == SG_W && p[3] == SG_H) icon[p[1]] = p + 4;
        p += 4 + (long)p[2] * p[3];
    }
    if (!icon[10]) return 0;
    for (int y = 0; y < SG_H; y++) {                                  /* the landscape: per row the most common colour */
        UWORD cnt[TS_COLORS];
        int best = 0;
        memset(cnt, 0, sizeof cnt);
        for (int k = 0; k < 14; k++) if (icon[k]) for (int x = 5; x < 30; x++) cnt[icon[k][y * SG_W + x] & 63]++;
        for (int c = 1; c < TS_COLORS; c++) if (cnt[c] > cnt[best]) best = c;
        row[y] = (UBYTE)best;
    }
    for (int c = 1; c < TS_COLORS; c++)                               /* the darkest colour for the shadow */
        if (pal[c * 3] + pal[c * 3 + 1] + pal[c * 3 + 2] < pal[dark * 3] + pal[dark * 3 + 1] + pal[dark * 3 + 2]) dark = c;
    {   const UBYTE *g = gl + 1, *end = gl + gllen;
        for (int i = 0; i < gl[0] && i < 3; i++) {
            UBYTE *o = out + (long)i * SG_W * SG_H;
            int w, h, ox, oy;
            if (g + 3 > end) return 0;
            w = g[1]; h = g[2];
            if (w > 23 || h > 22 || g + 3 + 4L * w * h > end) return 0;
            g += 3;
            memcpy(o, icon[10], SG_W * SG_H);                       /* the frame */
            for (int y = 3; y < 27; y++) memset(o + y * SG_W + 5, row[y], 25);
            ox = 5 + (25 - w) / 2; oy = 3 + (24 - h) / 2;
            for (int pass = 0; pass < 2; pass++)                      /* first the shadow 1 pixel down right, then the symbol */
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        const UBYTE *c = g + 4L * (y * w + x);
                        int tx = ox + x + 1 - pass, ty = oy + y + 1 - pass;
                        if (!c[3] || tx < 5 || tx >= 30 || ty < 3 || ty >= 27) continue;
                        if (!pass) o[ty * SG_W + tx] = (UBYTE)dark;
                        else {
                            long bd = 0x7fffffffL;
                            int bc = 0;
                            for (int q = 0; q < TS_COLORS; q++) {
                                long dr = c[0] - pal[q * 3], dg = c[1] - pal[q * 3 + 1], db = c[2] - pal[q * 3 + 2], dd = dr * dr + dg * dg + db * db;
                                if (dd < bd) { bd = dd; bc = q; }
                            }
                            o[ty * SG_W + tx] = (UBYTE)bc;
                        }
                    }
            g += 4L * w * h;
            made++;
        }
    }
    return made == 3 ? 3 : 0;
}

/* the objects of an MTS2 file as res/objects.bin has them (see main.c): 2 bytes count, per picture type, frame, width,
 * height, 4 bytes offset, then the pixels as pens (0 = transparent); doubled like the tiles (not the tool icons). NULL if
 * there are none. */
static UBYTE *load_objects(const UBYTE *d, long len, const UBYTE *gl, long gllen)
{
    const UBYTE *p = d + MTS_SIZE, *q;
    long need, at;
    int n, i;
    UBYTE *o, *tab;
    static UBYTE ex[3 * SG_W * SG_H];
    int nx;
    if (len < MTS_SIZE + 2 || memcmp(d, "MTS2", 4)) return NULL;
    n = (p[0] << 8) | p[1];
    need = 2 + 8L * n;
    for (i = 0, q = p + 2; i < n; i++) {                              /* check the sizes first */
        long sz;
        if (q + 4 > d + len) return NULL;
        sz = (long)q[2] * q[3];
        if (q[2] > 120 || q[3] > 120 || q + 4 + sz > d + len) return NULL;
        need += (q[0] == TS_ICONS ? 1 : 4) * sz; q += 4 + sz;
    }
    nx = n ? set_glyph_icons(d, len, gl, gllen, ex) : 0;
    need += nx * (8 + SG_W * SG_H);
    if (n == 0 || !(o = AllocVec(need, MEMF_ANY))) return NULL;
    o[0] = (UBYTE)((n + nx) >> 8); o[1] = (UBYTE)(n + nx);
    tab = o + 2; at = 2 + 8L * (n + nx);
    for (i = 0, q = p + 2; i < n; i++, tab += 8) {
        int w = q[2], h = q[3], f = q[0] == TS_ICONS ? 0 : 1;          /* the icons are imported at their size, the rest doubled */
        UBYTE *dst = o + at;
        tab[0] = q[0]; tab[1] = q[1]; tab[2] = (UBYTE)(w << f); tab[3] = (UBYTE)(h << f);
        tab[4] = (UBYTE)(at >> 24); tab[5] = (UBYTE)(at >> 16); tab[6] = (UBYTE)(at >> 8); tab[7] = (UBYTE)at;
        q += 4;
        for (int y = 0; y < h << f; y++)
            for (int x = 0; x < w << f; x++) {
                UBYTE c = q[(y >> f) * w + (x >> f)];
                *dst++ = c == 255 ? 0 : (UBYTE)(TS_PEN0 + (c & 63));
            }
        at += ((long)w * h) << (2 * f); q += (long)w * h;
    }
    for (i = 0; i < nx; i++, tab += 8) {                              /* query, chalk, eraser in the set's style */
        tab[0] = TS_ICONS; tab[1] = (UBYTE)(15 + i); tab[2] = SG_W; tab[3] = SG_H;
        tab[4] = (UBYTE)(at >> 24); tab[5] = (UBYTE)(at >> 16); tab[6] = (UBYTE)(at >> 8); tab[7] = (UBYTE)at;
        for (int j = 0; j < SG_W * SG_H; j++) o[at + j] = (UBYTE)(TS_PEN0 + (ex[i * SG_W * SG_H + j] & 63));
        at += SG_W * SG_H;
    }
    return o;
}

int tileset_load(int i, UBYTE *tiles, UBYTE *palette, UBYTE **objects)
{
    char path[80];
    long len;
    UBYTE *d;
    if (objects) *objects = NULL;
    if (i < 0 || i >= nsets) return 0;
    snprintf(path, sizeof path, "PROGDIR:gfx/%s.mts", (sets[i].file16[0] && (tileset_prefer16 || !sets[i].file[0])) ? sets[i].file16 : sets[i].file);
    if (!(d = read_all(path, &len))) return 0;
    app_log(path);                                                    /* DEBUG: which file (of a pair) */
    {   int p3 = !memcmp(d, "MTS3", 4) || !memcmp(d, "MTSE", 4);
        if (len < MTS_SIZE || (memcmp(d, "MTS1", 4) && memcmp(d, "MTS2", 4) && !p3) || (p3 && len < MTS3_SIZE)) { FreeVec(d); return 0; }
        loaded16 = !memcmp(d, "MTSE", 4);
    }
    memcpy(palette + TS_PEN0 * 3, d + 36, TS_COLORS * 3);
    if (!memcmp(d, "MTS3", 4) || loaded16) {                          /* painted: 16 x 16 as they are */
        const UBYTE *src = d + 36 + TS_COLORS * 3;
        for (long i = 0; i < NTILES * 256L; i++) tiles[i] = (UBYTE)(TS_PEN0 + (src[i] & 63));
    } else {   const UBYTE *src = d + 36 + TS_COLORS * 3;
        for (int t = 0; t < NTILES; t++, src += 64) {                    /* every pixel twice in both directions */
            UBYTE *dst = tiles + (long)t * 256;
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) dst[y * 16 + x] = (UBYTE)(TS_PEN0 + (src[(y >> 1) * 8 + (x >> 1)] & 63));
        }
    }
    if (objects) {
        long gllen = 0;
        UBYTE *gl = read_all("PROGDIR:res/setglyphs.bin", &gllen);
        *objects = load_objects(d, len, gl, gllen);
        if (gl) FreeVec(gl);
    }
    FreeVec(d);
    return 1;
}

/* ---- import ---- */
static long unpack(const UBYTE *src, long n, UBYTE *out, long usize)
{
    static const UBYTE key[5] = { 0xab, 0xfe, 0x13, 0xff, 0xae };
    static UBYTE ring[4096];
    long i = 0, o = 0;
    int r = 4096 - 18, k = 0;
    unsigned flags = 0, c, a, b;
    memset(ring, ' ', sizeof ring);
#define GET(v) do { if (i >= n) return o; v = src[i++] ^ key[k]; if (++k == 5) k = 0; } while (0)
    while (o < usize) {
        flags >>= 1;
        if (!(flags & 0x100)) { GET(c); flags = c | 0xff00; }
        if (flags & 1) { GET(c); out[o++] = (UBYTE)c; ring[r] = (UBYTE)c; r = (r + 1) & 4095; }
        else {
            GET(a); GET(b);
            int pos = (int)(a | ((b & 0xf0) << 4)), len = (int)(b & 15) + 3;
            for (int j = 0; j < len && o < usize; j++) { c = ring[(pos + j) & 4095]; out[o++] = (UBYTE)c; ring[r] = (UBYTE)c; r = (r + 1) & 4095; }
        }
    }
#undef GET
    return o;
}

static long be32(const UBYTE *p) { return ((long)p[0] << 24) | ((long)p[1] << 16) | ((long)p[2] << 8) | p[3]; }

/* bitplanes -> colour numbers, 8 pixels at a time: spread[b] has one byte per bit of b (0 or 1, the left pixel first) */
static ULONG spread[256][2];
static void planar_row(const UBYTE *src, long ps, int planes, int w, UBYTE *out)
{
    if (!spread[255][0]) for (int b = 0; b < 256; b++)
        for (int x = 0; x < 8; x++) if (b & (0x80 >> x)) spread[b][x >> 2] |= 1UL << (8 * (3 - (x & 3)));
    for (int x = 0; x < w; x += 8, src++) {
        ULONG hi = 0, lo = 0;
        for (int p = 0; p < planes; p++) { const ULONG *t = spread[src[p * ps]]; hi |= t[0] << p; lo |= t[1] << p; }
        for (int j = 0; j < 8 && x + j < w; j++) out[x + j] = (UBYTE)((j < 4 ? hi >> (8 * (3 - j)) : lo >> (8 * (7 - j))) & 0xff);
    }
}

/* a packed file of the disk, unpacked; its tag and name (32 characters + 0); NULL if it is not one or not wanted.
 * want: NULL = a set (GSET) or the first part of the original (CLAS "OrigPart1"), else a CLAS file whose name starts with
 * want. Checked before unpacking: the disks also hold SIM.DAT and BASE.DAT, which take long to unpack. */
static UBYTE *load_packed(const char *path, const char *want, char *tag, char *name, long *usize)
{
    UBYTE *d, *u = NULL;
    long len, psize;
    tlog(NULL, NULL);
    if (!(d = read_all(path, &len))) return NULL;
    tlog("read", path);
    if (len >= 44) {
        memcpy(tag, d, 4); tag[4] = 0;
        memcpy(name, d + 4, 32); name[32] = 0;
        psize = be32(d + 36); *usize = be32(d + 40);
        if (want ? strcmp(tag, "CLAS") || strncmp(name, want, strlen(want))
                 : strcmp(tag, "GSET") && (strcmp(tag, "CLAS") || strncmp(name, "OrigPart1", 9))) { FreeVec(d); return NULL; }
        if (psize <= len - 44 && *usize > 0 && *usize <= 400000L && (u = AllocVec(*usize, MEMF_ANY)))
            if (unpack(d + 44, psize, u, *usize) != *usize) { FreeVec(u); u = NULL; }
        tlog("unpack", tag);
    }
    FreeVec(d);
    return u;
}

static int be16(const UBYTE *p) { return (p[0] << 8) | p[1]; }

/* where a picture is: the number of different pointers in the table below its own (a table may name a picture twice) */
static int ptr_rank(const UBYTE *tab, int count, long ptr)
{
    int rank = 0;
    for (int j = 0; j < count; j++) {
        long pj = be32(tab + 20 * j + 10);
        int first = 1;
        if (pj >= ptr) continue;
        for (int m = 0; m < j; m++) if (be32(tab + 20 * m + 10) == pj) first = 0;
        rank += first;
    }
    return rank;
}

/* the objects of the groups g in the unpacked file u, in our format (see the top) at out (NULL: only count);
 * returns the bytes, *n counts the pictures. A group that does not look right is left out. */
static long put_objects(const UBYTE *u, long usize, const struct objgrp *g, UBYTE *out, int *n)
{
    long size = 0;
    for (; g->type; g++) {
        const UBYTE *tab = u + g->table, *data = tab + 20L * g->count;
        int k, ok = g->table + 20L * g->count <= usize;
        for (k = 0; ok && k < g->count; k++) {                        /* every entry: a plausible picture inside the file */
            const UBYTE *e = tab + 20 * k;
            int w = be16(e + 4), h = be16(e + 6), d = be16(e + 8), wb = (w + 15) / 16 * 2, rank = ptr_rank(tab, g->count, be32(e + 10));
            if (w < 1 || w > 60 || h < 1 || h > 60 || (d != 6 && d != 7) || e[14] != 63 || 7L * wb * h > g->stride ||
                (data - u) + (long)rank * g->stride + 7L * wb * h > usize) ok = 0;
        }
        if (!ok) continue;
        for (k = 0; k < g->count; k++) {
            const UBYTE *e = tab + 20 * k, *src;
            int w = be16(e + 4), h = be16(e + 6), wb = (w + 15) / 16 * 2, rank = ptr_rank(tab, g->count, be32(e + 10));
            long ps = (long)wb * h;
            src = data + (long)rank * g->stride;
            if (out) {
                UBYTE *o = out + size;
                o[0] = g->type; o[1] = (UBYTE)k; o[2] = (UBYTE)w; o[3] = (UBYTE)h; o += 4;
                for (int y = 0; y < h; y++, o += w) {
                    UBYTE m[64];
                    planar_row(src + (long)y * wb, ps, 6, w, o);
                    planar_row(src + 6 * ps + (long)y * wb, 0, 1, w, m);  /* the mask */
                    for (int x = 0; x < w; x++) if (!m[x]) o[x] = 255;
                }
            }
            size += 4 + (long)w * h;
            (*n)++;
        }
    }
    return size;
}

/* a picture as colour numbers: a planar icon (6 bitplanes) or 4 x 4 tiles of the map, decoded once into px */
struct pic { const UBYTE *data; int wb, h, tile0; UBYTE px[32 * 32]; };
static void pic_decode(struct pic *p, int w)
{
    for (int y = 0; y < p->h; y++)
        for (int x = 0; x < w; x++) {
            const UBYTE *src;
            int v = 0, bit = 7 - (x & 7);
            long at, ps;
            if (p->tile0 >= 0) { src = p->data + (long)(p->tile0 + (y >> 3) * 4 + (x >> 3)) * 48; at = y & 7; ps = 8; }
            else { src = p->data; at = (long)y * p->wb + (x >> 3); ps = (long)p->wb * p->h; }
            for (int q = 0; q < 6; q++) v |= ((src[q * ps + at] >> bit) & 1) << q;
            p->px[y * w + x] = (UBYTE)v;
        }
}

/* finding the nearest of the 64 colours, made fast for a 68030: squares from a table, a picture of one colour gives that
 * colour's own answer (canon), and recent answers are remembered (cache). The answers are the same as a plain search. */
#define NC_CACHE 512
struct nearest {
    const UBYTE *pal;
    UBYTE canon[TS_COLORS];
    ULONG key[NC_CACHE];                                              /* r << 16 | g << 8 | b, 0xffffffff = empty */
    UBYTE val[NC_CACHE];
};
static ULONG nc_sq[511];                                              /* nc_sq[d + 255] = d * d */

static UBYTE nc_search(const struct nearest *nc, int r, int g, int b)
{
    const ULONG *sr = nc_sq + 255 + r, *sg = nc_sq + 255 + g, *sb = nc_sq + 255 + b;
    const UBYTE *pp = nc->pal;
    ULONG best = 0xffffffffUL;
    int c = 0;
    for (int q = 0; q < TS_COLORS; q++, pp += 3) {
        ULONG dd = sr[-pp[0]] + sg[-pp[1]] + sb[-pp[2]];
        if (dd < best) { best = dd; c = q; if (!dd) break; }       /* nothing comes before an exact match */
    }
    return (UBYTE)c;
}

static void nc_init(struct nearest *nc, const UBYTE *pal)
{
    if (!nc_sq[0]) for (int d = -255; d <= 255; d++) nc_sq[d + 255] = (ULONG)(d * d);
    nc->pal = pal;
    for (int q = 0; q < TS_COLORS; q++) nc->canon[q] = nc_search(nc, pal[q * 3], pal[q * 3 + 1], pal[q * 3 + 2]);
    memset(nc->key, 0xff, sizeof nc->key);
}

/* the colour of pixel (x, y) of the picture scaled from sw x sh to dw x dh: the average of the old pixels it covers
 * (weighted by how much), then the nearest of the 64 colours. In x the new pixel covers [x * sw, (x + 1) * sw) where old
 * pixel s covers [s * dw, (s + 1) * dw); the same in y. */
static UBYTE pic_scaled(const struct pic *p, int sw, int sh, int dw, int dh, int x, int y, struct nearest *nc)
{
    const UBYTE *pal = nc->pal;
    long r = 0, g = 0, b = 0, wsum = 0;
    int first = -1, mixed = 0;
    ULONG key, h;
    for (int sy = y * sh / dh; sy < sh && sy * dh < (y + 1) * sh; sy++) {
        long wy = ((y + 1) * sh < (sy + 1) * dh ? (y + 1) * sh : (sy + 1) * dh) - (y * sh > sy * dh ? y * sh : sy * dh);
        for (int sx = x * sw / dw; sx < sw && sx * dw < (x + 1) * sw; sx++) {
            long wx = ((x + 1) * sw < (sx + 1) * dw ? (x + 1) * sw : (sx + 1) * dw) - (x * sw > sx * dw ? x * sw : sx * dw), w;
            int v;
            if (wx <= 0 || wy <= 0) continue;
            v = p->px[sy * sw + sx];
            if (first < 0) first = v; else if (v != first) mixed = 1;
            w = wx * wy;
            r += w * pal[v * 3]; g += w * pal[v * 3 + 1]; b += w * pal[v * 3 + 2]; wsum += w;
        }
    }
    if (!wsum) return nc_search(nc, 0, 0, 0);
    if (!mixed) return nc->canon[first];                             /* the average of one colour is that colour */
    r /= wsum; g /= wsum; b /= wsum;
    key = ((ULONG)r << 16) | ((ULONG)g << 8) | (ULONG)b;
    h = (key ^ (key >> 7) ^ (key >> 15)) & (NC_CACHE - 1);
    if (nc->key[h] != key) { nc->key[h] = key; nc->val[h] = nc_search(nc, (int)r, (int)g, (int)b); }
    return nc->val[h];
}

#define NUCLEAR_TILE0 811                                           /* the nuclear power plant: tiles 811..826, 4 x 4 */

/* the tool icons behind the table at u + tab, enlarged 1.5 times, in our format at out (NULL: only count); pal = the 64
 * colours R,G,B. A 15th icon is made for the nuclear power plant (the old game asked for coal or nuclear behind one
 * icon): the frame of the power plant icon around the set's nuclear plant from its tiles (tiles: the tiles of the set).
 * Returns the bytes, *n counts the pictures. Nothing if the table does not look right. */
static long put_icons(const UBYTE *u, long usize, long tab, const UBYTE *pal, const UBYTE *tiles, UBYTE *out, int *n)
{
    const UBYTE *t = u + tab, *data = t + 20 * 14;
    UBYTE *plant = NULL;
    struct nearest *nc = NULL;
    struct pic *pc = NULL;
    long size = 0, start[14];
    int k, j, pw = 0, ph = 0;
    if (tab + 20 * 14 > usize) return 0;
    for (k = 0; k < 14; k++) {                                        /* all 14 plausible */
        const UBYTE *e = t + 20 * k;
        int w = be16(e + 4), h = be16(e + 6);
        if (w < 8 || w > 32 || h < 8 || h > 32 || be16(e + 8) != 6 || e[14] != 63) return 0;
    }
    {   long slot = 0;                                                /* every picture has a place of the largest size (the 22 x 19
                                                                         icon leaves a row free, where a copy of its Image structure
                                                                         lies), in the order of the pointers */
        for (k = 0; k < 14; k++) { long sz = (be16(t + 20 * k + 4) + 15) / 16 * 2 * be16(t + 20 * k + 6) * 6L; if (sz > slot) slot = sz; }
        if ((data - u) + 14 * slot > usize) return 0;
        for (k = 0; k < 14; k++) {
            int below = 0;
            for (j = 0; j < 14; j++) below += be32(t + 20 * j + 10) < be32(t + 20 * k + 10);
            start[k] = (data - u) + below * slot;
        }
    }
    if (out) {                                                        /* big for the stack: from the heap */
        if (!(nc = AllocVec(sizeof *nc + sizeof *pc, MEMF_ANY))) return 0;
        pc = (struct pic *)(nc + 1);
        nc_init(nc, pal);
    }
    for (k = 0; k < 14; k++) {
        const UBYTE *e = t + 20 * k;
        int w = be16(e + 4), h = be16(e + 6), nw = w * 3 / 2, nh = h * 3 / 2;
        if (out) {
            pc->data = u + start[k]; pc->wb = (w + 15) / 16 * 2; pc->h = h; pc->tile0 = -1;
            pic_decode(pc, w);
            UBYTE *o = out + size;
            o[0] = TS_ICONS; o[1] = (UBYTE)k; o[2] = (UBYTE)nw; o[3] = (UBYTE)nh; o += 4;
            if (k == 10) { plant = o; pw = nw; ph = nh; }               /* the power plant: its frame for the nuclear one */
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++) *o++ = pic_scaled(pc, w, h, nw, nh, x, y, nc);
        }
        if (k == 10) { pw = nw; ph = nh; }
        size += 4 + (long)nw * nh;
        (*n)++;
    }
    if (tiles && pw == 33 && ph == 30) {                              /* the frame of a 22 x 20 icon: 3 columns left, 2 rows at the top,
                                                                         2 columns right and 2 rows at the bottom, here 1.5 times */
        if (out) {
            UBYTE *o = out + size;
            pc->data = tiles; pc->wb = 0; pc->h = 32; pc->tile0 = NUCLEAR_TILE0;
            pic_decode(pc, 32);
            o[0] = TS_ICONS; o[1] = 14; o[2] = 33; o[3] = 30; o += 4;
            memcpy(o, plant, 33 * 30);
            for (int y = 3; y < 27; y++)                                 /* inside: x 5..29, y 3..26 = 25 x 24 */
                for (int x = 5; x < 30; x++) o[y * 33 + x] = pic_scaled(pc, 32, 32, 25, 24, x - 5, y - 3, nc);
        }
        size += 4 + 33 * 30;
        (*n)++;
    }
    if (nc) FreeVec(nc);
    return size;
}

/* one file of the disk: 1 = imported (its name appended to msg), 0 = not a set */
static int import_file(const char *path, char *msg, int msglen)
{
    UBYTE *u, *u2 = NULL, *o = NULL;
    long usize, usize2 = 0, osize;
    char tag[5], name[33], tag2[5], name2[33], file[32], out[80];
    int ok = 0, orig, nobj = 0;
    if (!(u = load_packed(path, NULL, tag, name, &usize))) return 0;
    orig = !strcmp(tag, "CLAS") && !strncmp(name, "OrigPart1", 9);
    if ((strcmp(tag, "GSET") && !orig) || usize < SD_NEED) goto done;
    if (orig) {                                                       /* ship, tornado and train of the original: clas2.dat beside it */
        char p2[300];
        strncpy(p2, path, sizeof p2 - 1); p2[sizeof p2 - 1] = 0;
        *PathPart((STRPTR)p2) = 0;
        if (AddPart((STRPTR)p2, (CONST_STRPTR)"clas2.dat", sizeof p2)) u2 = load_packed(p2, "OrigPart2", tag2, name2, &usize2);
    }
    osize = MTS_SIZE + 2 + put_objects(u, usize, orig ? obj_orig1 : obj_gset, NULL, &nobj);
    if (u2) osize += put_objects(u2, usize2, obj_orig2, NULL, &nobj);
    osize += orig ? (u2 ? put_icons(u2, usize2, ICONS_ORIG2, NULL, u + SD_TILES, NULL, &nobj) : 0) : put_icons(u, usize, ICONS_GSET, NULL, u + SD_TILES, NULL, &nobj);
    tlog("count", NULL);
    if (!(o = AllocVec(osize, MEMF_ANY | MEMF_CLEAR))) goto done;
    {   char *dot = strrchr(name, '.');                               /* "Moon Colony.SimData" -> "Moon Colony" */
        if (dot) *dot = 0;
        if (orig) strcpy(name, "SimCity (Original)");
    }
    memcpy(o, "MTS2", 4);
    memcpy(o + 4, name, strlen(name));                                /* name is at most 32 characters; o is cleared */
    for (int c = 0; c < 32; c++) {                                    /* 12 bit colours, the second half at half brightness (EHB) */
        int w = (u[SD_PAL + 2 * c] << 8) | u[SD_PAL + 2 * c + 1];
        int r = (w >> 8) & 15, g = (w >> 4) & 15, b = w & 15;
        UBYTE *p = o + 36 + c * 3, *h = o + 36 + (c + 32) * 3;
        p[0] = (UBYTE)(r * 17); p[1] = (UBYTE)(g * 17); p[2] = (UBYTE)(b * 17);
        h[0] = (UBYTE)((r >> 1) * 17); h[1] = (UBYTE)((g >> 1) * 17); h[2] = (UBYTE)((b >> 1) * 17);
    }
    {   const UBYTE *src = u + SD_TILES;
        UBYTE *dst = o + 36 + TS_COLORS * 3;
        for (int t = 0; t < NTILES; t++, src += 48, dst += 64)          /* 6 bitplanes -> one colour number per pixel */
            for (int y = 0; y < 8; y++) planar_row(src + y, 8, 6, 8, dst + y * 8);
    }
    tlog("tiles", NULL);
    {   long at = MTS_SIZE + 2;
        int n = 0;
        at += put_objects(u, usize, orig ? obj_orig1 : obj_gset, o + at, &n);
        if (u2) at += put_objects(u2, usize2, obj_orig2, o + at, &n);
        tlog("objects", NULL);
        if (!orig) at += put_icons(u, usize, ICONS_GSET, o + 36, u + SD_TILES, o + at, &n);       /* the colours are in o already */
        else if (u2) at += put_icons(u2, usize2, ICONS_ORIG2, o + 36, u + SD_TILES, o + at, &n);
        o[MTS_SIZE] = (UBYTE)(n >> 8); o[MTS_SIZE + 1] = (UBYTE)n;
        tlog("icons", NULL);
    }
    {   int n = 0;                                                        /* file name: letters and digits, the rest '_' */
        for (const char *s = name; *s && n < 30; s++) file[n++] = ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9')) ? *s : '_';
        file[n] = 0;
    }
    snprintf(out, sizeof out, "PROGDIR:gfx/%s.mts", file);
    {   BPTR f = Open((CONST_STRPTR)out, MODE_NEWFILE);
        if (f) { ok = Write(f, o, osize) == osize; Close(f); if (!ok) DeleteFile((CONST_STRPTR)out); }
    }
    tlog("write", out);
    if (ok) { int l = strlen(msg); snprintf(msg + l, msglen - l, "%s%s", l ? ", " : "", name); }
done:
    if (o) FreeVec(o);
    if (u2) FreeVec(u2);
    FreeVec(u);
    return ok;
}

int tileset_import(const char *path, char *msg, int msglen)
{
    char dir[256];
    BPTR lock, gfx;
    struct FileInfoBlock *fib;
    int n = 0;
    msg[0] = 0;
    strncpy(dir, path, sizeof dir - 1); dir[sizeof dir - 1] = 0;
    *PathPart((STRPTR)dir) = 0;                                       /* the drawer of the chosen file: all sets on the disk */
    if ((gfx = Lock((CONST_STRPTR)"PROGDIR:gfx", ACCESS_READ))) UnLock(gfx);
    else if ((gfx = CreateDir((CONST_STRPTR)"PROGDIR:gfx"))) UnLock(gfx);
    else return 0;
    if (!(lock = Lock((CONST_STRPTR)dir, ACCESS_READ))) return import_file(path, msg, msglen);
    if ((fib = AllocDosObject(DOS_FIB, NULL))) {
        if (Examine(lock, fib)) while (ExNext(lock, fib)) {
            char p[300];
            if (fib->fib_DirEntryType > 0 || fib->fib_Size < 44) continue;
            strcpy(p, dir);
            if (!AddPart((STRPTR)p, fib->fib_FileName, sizeof p)) continue;
            n += import_file(p, msg, msglen);
        }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(lock);
    return n;
}

/* ---- the tile template: where each tile is in the picture to paint on ----
 * Buildings of several tiles are put together as they stand on the map (their tiles are numbered row by row, see
 * ZonePlop in s_zone.c), with one empty tile between them; single tiles (terrain, roads, power lines, rails, small houses,
 * animations) run in rows of 32. The order: tiles 0-239 (terrain, roads, power, rail); the 3x3 zones (empty residential,
 * 16 residential, hospital, church, empty commercial, 20 commercial, empty industrial, 8 industrial, fire and police
 * station); airport 6x6, seaport, coal plant, stadium (empty and full) and nuclear plant 4x4; the small houses 249-260
 * and the tiles 827-959. Reading a painted template back in will use the same table. */
#define TPL_COLS 32
static const struct { short start; UBYTE w, h; } tpl_parts[] = {
    { 0, 0, 240 },                                                    /* w 0: a run of h single tiles */
    { 240, 3, 3 },
    { 261, 3, 3 }, { 270, 3, 3 }, { 279, 3, 3 }, { 288, 3, 3 }, { 297, 3, 3 }, { 306, 3, 3 }, { 315, 3, 3 }, { 324, 3, 3 },
    { 333, 3, 3 }, { 342, 3, 3 }, { 351, 3, 3 }, { 360, 3, 3 }, { 369, 3, 3 }, { 378, 3, 3 }, { 387, 3, 3 }, { 396, 3, 3 },
    { 405, 3, 3 }, { 414, 3, 3 }, { 423, 3, 3 },
    { 432, 3, 3 }, { 441, 3, 3 }, { 450, 3, 3 }, { 459, 3, 3 }, { 468, 3, 3 }, { 477, 3, 3 }, { 486, 3, 3 }, { 495, 3, 3 },
    { 504, 3, 3 }, { 513, 3, 3 }, { 522, 3, 3 }, { 531, 3, 3 }, { 540, 3, 3 }, { 549, 3, 3 }, { 558, 3, 3 }, { 567, 3, 3 },
    { 576, 3, 3 }, { 585, 3, 3 }, { 594, 3, 3 }, { 603, 3, 3 },
    { 612, 3, 3 },
    { 621, 3, 3 }, { 630, 3, 3 }, { 639, 3, 3 }, { 648, 3, 3 }, { 657, 3, 3 }, { 666, 3, 3 }, { 675, 3, 3 }, { 684, 3, 3 },
    { 761, 3, 3 }, { 770, 3, 3 },
    { 709, 6, 6 }, { 693, 4, 4 }, { 745, 4, 4 }, { 779, 4, 4 }, { 795, 4, 4 }, { 811, 4, 4 },
    { 249, 0, 12 }, { 827, 0, 133 },
};

/* the place of every tile (in tiles) in pos[n][0..1]; returns the height of the picture in tiles */
int tileset_tpl_layout(UBYTE pos[][2])
{
    int x = 0, y = 0, rowh = 0, run = 0, lastw = 0;
    for (unsigned i = 0; i < sizeof tpl_parts / sizeof tpl_parts[0]; i++) {
        int s = tpl_parts[i].start, w = tpl_parts[i].w, h = tpl_parts[i].h;
        if (!w) {                                                     /* a run of single tiles: on a new row */
            if (x || rowh) { y += rowh + 1; x = 0; }
            for (int t = s; t < s + h; t++) {
                if (x >= TPL_COLS) { x = 0; y++; }
                pos[t][0] = (UBYTE)x++; pos[t][1] = (UBYTE)y;
            }
            rowh = 1; run = 1; lastw = 0;
        } else {
            if (run || x + w > TPL_COLS || ((w > 3) != (lastw > 3) && x)) { y += rowh + 1; x = 0; rowh = 0; }   /* the big buildings on a row of their own */
            for (int j = 0; j < h; j++)
                for (int k = 0; k < w; k++) { pos[s + j * w + k][0] = (UBYTE)(x + k); pos[s + j * w + k][1] = (UBYTE)(y + j); }
            x += w + 1; if (h > rowh) rowh = h; run = 0; lastw = w;
        }
    }
    return y + rowh;
}

/* ---- reading a painted tile template back in ---- */
static long be32u(const UBYTE *p) { return ((long)p[0] << 24) | ((long)p[1] << 16) | ((long)p[2] << 8) | p[3]; }

/* where the set from the picture at path goes: its name (the file name without .iff and "_tiles", '_' as spaces) and
 * PROGDIR:gfx/<name>.mts */
/* the number of planes of an IFF ILBM picture (its BMHD), 0 if it is not one */
static int ilbm_depth(const char *path)
{
    UBYTE b[256];
    long n = 0, at;
    BPTR f = Open((CONST_STRPTR)path, MODE_OLDFILE);
    if (!f) return 0;
    n = Read(f, b, sizeof b);
    Close(f);
    if (n < 12 || memcmp(b, "FORM", 4) || memcmp(b + 8, "ILBM", 4)) return 0;
    for (at = 12; at + 8 + 20 <= n; at += 8 + be32u(b + at + 4) + (be32u(b + at + 4) & 1))
        if (!memcmp(b + at, "BMHD", 4)) return b[at + 8 + 8];
    return 0;
}

void tileset_template_target(const char *path, char *name, int namelen, char *out, int outlen)
{
    const char *fp = (const char *)FilePart((STRPTR)path);
    char f[34];
    int l, n = 0, dp = ilbm_depth(path), ecs = dp > 0 && dp <= 4;      /* 16 colours or fewer: the ECS version, gfx/<name>_ECS.mts */
    snprintf(name, namelen, "%.32s", fp);
    l = strlen(name);
    if (l > 4 && (!strcasecmp(name + l - 4, ".iff") || !strcasecmp(name + l - 4, ".ilb"))) name[l -= 4] = 0;
    else if (l > 5 && !strcasecmp(name + l - 5, ".ilbm")) name[l -= 5] = 0;
    if (l > 6 && !strcasecmp(name + l - 6, "_tiles")) name[l -= 6] = 0;
    if (l > 4 && !strcasecmp(name + l - 4, "_ecs")) name[l -= 4] = 0;    /* "Town_ecs_tiles.iff": the ECS version of "Town" */
    for (char *c = name; *c; c++) if (*c == '_') *c = ' ';
    if (!name[0]) snprintf(name, namelen, "Painted");
    for (const char *c = name; *c && n < 30; c++) f[n++] = ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9')) ? *c : '_';
    f[n] = 0;
    snprintf(out, outlen, "PROGDIR:gfx/%s%s.mts", f, ecs ? "_ECS" : "");
}

/* An IFF ILBM picture painted on the tile template (Deluxe Paint, Personal Paint, ...) -> a set with 16 x 16 tiles in
 * the file out (MTS3). The picture must be 512 pixels wide and at least as high as the template, with at most 6 planes
 * (64 colours; 7 or 8 are taken when no pixel uses a colour above 63); uncompressed or ByteRun1, a mask plane is skipped;
 * Extra Half-Brite pictures (CAMG) with 32 colours in the CMAP get the other 32 at half brightness. Returns TT_OK or what
 * was wrong. */
int tileset_read_template(const char *path, const char *name, const char *out)
{
    UBYTE *d, *o = NULL, *rowp = NULL, *chunky = NULL, *pal;
    const UBYTE *bmhd = NULL, *cmap = NULL, *body = NULL, *bend = NULL;
    long len, ncmap = 0, camg = 0, at;
    int w, h, depth, comp, mask, rb, rows, err = TT_OK;
    static UBYTE pos[NTILES][2];
    static short grid[64][TPL_COLS];
    if (!(d = read_all(path, &len))) return TT_READ;
    if (len < 12 || memcmp(d, "FORM", 4) || memcmp(d + 8, "ILBM", 4)) { err = TT_NOTILBM; goto done; }
    for (at = 12; at + 8 <= len; ) {                                  /* the chunks */
        long n = be32u(d + at + 4);
        if (n < 0 || at + 8 + n > len) n = len - at - 8;              /* a cut-off file: take what is there */
        if (!memcmp(d + at, "BMHD", 4) && n >= 20) bmhd = d + at + 8;
        else if (!memcmp(d + at, "CMAP", 4)) { cmap = d + at + 8; ncmap = n / 3; }
        else if (!memcmp(d + at, "CAMG", 4) && n >= 4) camg = be32u(d + at + 8);
        else if (!memcmp(d + at, "BODY", 4)) { body = d + at + 8; bend = body + n; }
        at += 8 + n + (n & 1);
    }
    if (!bmhd || !body) { err = TT_NOTILBM; goto done; }
    w = (bmhd[0] << 8) | bmhd[1]; h = (bmhd[2] << 8) | bmhd[3]; depth = bmhd[8]; mask = bmhd[9]; comp = bmhd[10];
    rows = tileset_tpl_layout(pos);
    if (w != TPL_COLS * 16 || h < rows * 16 || rows > 64) { err = TT_SIZE; goto done; }
    if (depth < 1 || depth > 8 || comp > 1) { err = TT_FORMAT; goto done; }
    for (int y = 0; y < rows; y++) for (int x = 0; x < TPL_COLS; x++) grid[y][x] = -1;
    for (int n = 0; n < NTILES; n++) grid[pos[n][1]][pos[n][0]] = (short)n;
    rb = (w + 15) / 16 * 2;
    if (!(o = AllocVec(MTS3_SIZE + 2, MEMF_ANY | MEMF_CLEAR)) || !(rowp = AllocVec(9L * rb + w, MEMF_ANY))) { err = TT_MEMORY; goto done; }
    chunky = rowp + 9L * rb;
    memcpy(o, depth <= 4 ? "MTSE" : "MTS3", 4);                      /* 16 colours or fewer: the ECS version */
    memcpy(o + 4, name, strlen(name) < 32 ? strlen(name) : 32);
    pal = o + 36;
    for (int c = 0; c < TS_COLORS; c++) {                             /* the colours; EHB: the second 32 at half brightness */
        if (c < ncmap) memcpy(pal + c * 3, cmap + c * 3, 3);
        else if ((camg & 0x80) && c >= 32 && c - 32 < ncmap)
            for (int k = 0; k < 3; k++) pal[c * 3 + k] = (UBYTE)(((cmap[(c - 32) * 3 + k] >> 4) >> 1) * 17);
    }
    {   const UBYTE *b = body;
        int planes = depth + (mask == 1);
        for (int y = 0; y < rows * 16; y++) {
            for (int p = 0; p < planes; p++) {                        /* one row of every plane */
                UBYTE *r = rowp + (long)p * rb;
                if (!comp) { if (b + rb > bend) { err = TT_FORMAT; goto done; } memcpy(r, b, rb); b += rb; }
                else for (int i = 0; i < rb; ) {                       /* ByteRun1 */
                    int c;
                    if (b >= bend) { err = TT_FORMAT; goto done; }
                    c = *b++;
                    if (c < 128) { if (b + c + 1 > bend || i + c + 1 > rb) { err = TT_FORMAT; goto done; } memcpy(r + i, b, c + 1); b += c + 1; i += c + 1; }
                    else if (c > 128) { if (b >= bend || i + 257 - c > rb) { err = TT_FORMAT; goto done; } memset(r + i, *b++, 257 - c); i += 257 - c; }
                }
            }
            planar_row(rowp, rb, depth, w, chunky);
            for (int x = 0; x < w; x++) {
                int n = grid[y >> 4][x >> 4];
                if (n < 0) continue;                                  /* a free place between the buildings */
                if (chunky[x] >= TS_COLORS) { err = TT_COLOURS; goto done; }
                o[36 + TS_COLORS * 3 + (long)n * 256 + (y & 15) * 16 + (x & 15)] = chunky[x];
            }
        }
    }
    {   BPTR f = Open((CONST_STRPTR)out, MODE_NEWFILE);
        int ok = 0;
        if (f) { ok = Write(f, o, MTS3_SIZE + 2) == MTS3_SIZE + 2; Close(f); if (!ok) DeleteFile((CONST_STRPTR)out); }
        if (!ok) err = TT_WRITE;
    }
done:
    if (rowp) FreeVec(rowp);
    if (o) FreeVec(o);
    FreeVec(d);
    return err;
}
