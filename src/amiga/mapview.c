/* Overview map (the "small map" of the original, 3x3 pixels per tile) with the overlays of
 * upstream g_map.c / g_smmaps.c: all, residential, commercial, industrial, power, roads,
 * population density, growth, traffic, pollution, crime, land value, fire and police coverage. */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
SimSprite *GetSprite(int type);          /* the core's (this file does not use graphics.library's) */
#include <stdio.h>
#include <string.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <exec/memory.h>
#include "l10n.h"
#include "mapview.h"

int map_visible;
int map_mode;

const char *const map_names[MAP_MODES] = {
    N_("All"), N_("Residential"), N_("Commercial"), N_("Industrial"), N_("Power grid"), N_("Roads and rails"),
    N_("Population density"), N_("Growth rate"), N_("Traffic"), N_("Pollution"), N_("Crime"), N_("Land value"),
    N_("Fire coverage"), N_("Police coverage")
};

static UBYTE *smalltiles;          /* 960 tiles * 4 x 3 palette indices (first 3 of each row used) */
static int mini_ok;                /* the mini map's colour table is made: cleared when the small tiles change */
static UBYTE mapbuf[MV_W * MV_H];

int map_load(void)
{
    BPTR f = Open((CONST_STRPTR)"PROGDIR:res/tilessm.bin", MODE_OLDFILE);
    if (!f) return 0;
    smalltiles = AllocVec(TILE_COUNT * 12, MEMF_ANY);
    if (!smalltiles || Read(f, smalltiles, TILE_COUNT * 12) != TILE_COUNT * 12) {
        Close(f);
        map_free();
        return 0;
    }
    Close(f);
    mini_ok = 0;
    return 1;
}

/* the small tiles from 16 x 16 tiles (an imported graphics set): 3 x 3 samples per tile */
void map_from_tiles(const UBYTE *tiles)
{
    if (!smalltiles && !(smalltiles = AllocVec(TILE_COUNT * 12, MEMF_ANY))) return;
    mini_ok = 0;
    for (int t = 0; t < TILE_COUNT; t++)
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 4; x++) smalltiles[t * 12 + y * 4 + x] = tiles[(long)t * 256 + (y * 5 + 3) * 16 + (x < 3 ? x * 5 + 3 : 15)];
}

void map_free(void)
{
    if (smalltiles) { FreeVec(smalltiles); smalltiles = NULL; }
}

/* value classes of upstream g_map.c GetCI(): none/low/medium/high/very high */
static int ci(int x)
{
    if (x < 50) return 0;
    if (x < 100) return 1;
    if (x < 150) return 2;
    if (x < 200) return 3;
    return 4;
}

/* class -> palette index (see ui.h): none, low, medium, high, very high, plus, very plus, minus, very minus */
static const UBYTE val_pen[9] = { 0, PEN_V_LGRAY, PEN_V_YELLOW, PEN_V_ORANGE, PEN_V_RED,
                                  PEN_V_DGREEN, PEN_V_LGREEN, PEN_V_ORANGE, PEN_V_YELLOW };

static void put_tile(int col, int row, int tile)
{
    const UBYTE *src = smalltiles + tile * 12;
    UBYTE *dst = mapbuf + row * MAP_PX * MV_W + col * MAP_PX;
    for (int y = 0; y < 3; y++, src += 4, dst += MV_W) { dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; }
}

/* the terrain of Map for the New City window: px x px pixels per tile (1..3) from the small tiles */
void map_preview(UBYTE *buf, int stride, int px) { map_preview_of(&Map[0][0], buf, stride, px); }

void map_preview_of(const short *m, UBYTE *buf, int stride, int px)
{
    for (int col = 0; col < WORLD_X; col++)
        for (int row = 0; row < WORLD_Y; row++) {
            unsigned tile = (unsigned short)m[col * WORLD_Y + row] & LOMASK;
            UBYTE *dst = buf + row * px * stride + col * px;
            if (tile >= TILE_COUNT) tile -= TILE_COUNT;
            for (int y = 0; y < px; y++, dst += stride)
                for (int x = 0; x < px; x++) dst[x] = smalltiles ? smalltiles[tile * 12 + y * 4 + x] : 0;
        }
}

/* the mini map below the speed buttons. Six views (mini_view): problems (the default), zones, traffic, pollution, crime,
 * land value. All but "zones" draw a calm base: free land dark grey, woods dark green, water dark blue, roads, rails and
 * wires mid grey, everything built light grey. "Problems" puts on it what needs attention: zones without power in red,
 * fires, floods, radiation, the monster and the tornado in orange, as blinking marks of at least 3 x 3 pixels. The value
 * views colour each tile by the class of the overview map (low / medium / high / very high). Tile numbers as in sim.h
 * (RIVER 2, WOODS_LOW 21, RUBBLE 44, FLOOD 48, RADTILE 52, FIRE 56, ROADBASE 64, RESBASE 240, COMBASE 423, INDBASE 612,
 * PORTBASE 693 ...). */
int mini_view;
const char *const mini_names[MINI_VIEWS] = { N_("Problems"), N_("Zones"), N_("Traffic"), N_("Pollution"), N_("Crime"), N_("Land value") };
static UBYTE mini_pen[TILE_COUNT], mini_calm[TILE_COUNT];
#define PEN_DARKGREY 2                       /* colours of the game's own palette (res/palette.bin) */
#define PEN_MIDGREY  7

static void mini_table(void)
{
    UBYTE dirt = smalltiles ? smalltiles[0 * 12 + 5] : 0, water = PEN_BAR;   /* water dark blue: its own tile colour is the blue of commercial zones */
    for (int t = 0; t < TILE_COUNT; t++) {
        mini_pen[t] = t == 0 ? dirt : t < 21 ? water : t < 44 ? PEN_V_DGREEN : t < 56 ? dirt : t < 64 ? PEN_V_RED :
                      t < 240 ? PEN_GREY : t < 423 ? PEN_V_LGREEN : t < 612 ? PEN_V_LBLUE : t < 693 ? PEN_V_YELLOW : PEN_V_LGRAY;
        mini_calm[t] = t == 0 ? PEN_DARKGREY : t < 21 ? water : t < 44 ? PEN_V_DGREEN : t < 64 ? PEN_DARKGREY :
                       t < 240 ? PEN_MIDGREY : PEN_V_LGRAY;
    }
}

static void mark(UBYTE *dst, int stride, int w, int h, int col, int row, UBYTE pen)   /* a 3 x 3 mark, clipped */
{
    for (int y = row - 1; y <= row + 1; y++)
        for (int x = col - 1; x <= col + 1; x++)
            if (x >= 0 && y >= 0 && x < w && y < h) dst[y * stride + x] = pen;
}

int map_mini(UBYTE *dst, int stride, int step, int blink)
{
    int w = WORLD_X / step, h = WORLD_Y / step, problems = 0;
    if (!mini_ok) { mini_table(); mini_ok = 1; }
    for (int row = 0; row < h; row++) {
        UBYTE *d = dst + row * stride;
        const short *m = &Map[0][row * step];
        for (int col = 0; col < w; col++, m += step * WORLD_Y) {
            unsigned t = (unsigned short)*m & LOMASK;
            if (t >= TILE_COUNT) t -= TILE_COUNT;
            if (mini_view == 1) { d[col] = mini_pen[t]; continue; }
            d[col] = mini_calm[t];
            if (mini_view >= 2) {                                /* the value views: the class of the half-size map, on mid grey (light grey is the lowest class) */
                if (t >= 64) d[col] = PEN_MIDGREY;
                int hx = col * step / 2, hy = row * step / 2, c;
                c = mini_view == 2 ? ci(TrfDensity[hx][hy]) : mini_view == 3 ? ci(10 + PollutionMem[hx][hy]) :
                    mini_view == 4 ? ci(CrimeMem[hx][hy]) : ci(LandValueMem[hx][hy]);
                if (c) d[col] = val_pen[c];
            }
        }
    }
    if (mini_view != 0) return 0;
    /* problems: every tile once, the marks over the calm map. A zone's mark covers the zone; fires, floods and radiation
     * get a 3 x 3 mark while there are few of them, one pixel each when there are many (they make areas of their own) */
    {   int few = 0;
        for (int x = 0; x < WORLD_X && few <= 16; x++)
            for (int y = 0; y < WORLD_Y; y++) {
                unsigned t = (unsigned short)Map[x][y] & LOMASK;
                if (t >= TILE_COUNT) t -= TILE_COUNT;
                if (t >= 48 && t < 64) few++;
            }
        few = few <= 16;
        for (int x = 0; x < WORLD_X; x++)
            for (int y = 0; y < WORLD_Y; y++) {
                unsigned short v = (unsigned short)Map[x][y];
                unsigned t = v & LOMASK;
                if (t >= TILE_COUNT) t -= TILE_COUNT;
                if ((v & ZONEBIT) && !(v & PWRBIT)) { problems++; if (blink) mark(dst, stride, w, h, x / step, y / step, PEN_V_RED); }
                else if (t >= 48 && t < 64) {                    /* flood, radiation, fire */
                    problems++;
                    if (!blink) continue;
                    if (few) mark(dst, stride, w, h, x / step, y / step, PEN_V_ORANGE);
                    else dst[(y / step) * stride + x / step] = PEN_V_ORANGE;
                }
            }
    }
    {   static const int kind[2] = { GOD, TOR };                /* the monster and the tornado */
        for (int k = 0; k < 2; k++) {
            SimSprite *sp = GetSprite(kind[k]);
            int tx, ty;
            if (!sp) continue;
            tx = (sp->x + sp->x_hot) >> 4; ty = (sp->y + sp->y_hot) >> 4;
            if (tx < 0 || ty < 0 || tx >= WORLD_X || ty >= WORLD_Y) continue;
            problems++;
            if (blink) mark(dst, stride, w, h, tx / step, ty / step, PEN_V_ORANGE);
        }
    }
    return problems;
}

static void fill3(int col, int row, UBYTE pen)
{
    UBYTE *dst = mapbuf + row * MAP_PX * MV_W + col * MAP_PX;
    for (int y = 0; y < 3; y++, dst += MV_W) { dst[0] = dst[1] = dst[2] = pen; }
}

/* the tile-filter modes of g_smmaps.c */
static void draw_tiles(int mode)
{
    for (int col = 0; col < WORLD_X; col++) {
        for (int row = 0; row < WORLD_Y; row++) {
            unsigned tile = (unsigned short)Map[col][row] & LOMASK;
            if (tile >= TILE_COUNT) tile -= TILE_COUNT;
            switch (mode) {
            case 1: if (tile > 422) tile = 0;
                break;                                                                    /* residential */
            case 2: if (tile > 609 || (tile >= 232 && tile < 423)) tile = 0;
                break;                                                                    /* commercial */
            case 3:                                                                       /* industrial */
                if ((tile >= 240 && tile <= 611) || (tile >= 693 && tile <= 851) ||
                    (tile >= 860 && tile <= 883) || tile >= 932) tile = 0;
                break;
            case 5: case 8:                                                               /* roads, traffic base */
                if (tile >= 240 || (tile >= 207 && tile <= 220) || tile == 223) tile = 0;
                break;
            }
            put_tile(col, row, tile);
        }
    }
}

static void draw_power(void)
{
    for (int col = 0; col < WORLD_X; col++) {
        for (int row = 0; row < WORLD_Y; row++) {
            unsigned short tile = (unsigned short)Map[col][row];
            if ((tile & LOMASK) >= TILE_COUNT) tile -= TILE_COUNT;
            if ((tile & LOMASK) <= 63) put_tile(col, row, tile & LOMASK);
            else if (tile & ZONEBIT) fill3(col, row, (tile & PWRBIT) ? PEN_V_RED : PEN_V_LBLUE);
            else if (tile & CONDBIT) fill3(col, row, PEN_V_LGRAY);
            else put_tile(col, row, 0);
        }
    }
}

/* stippled rectangle like upstream drawRect(): every other pixel */
static void rect(int cls, int x, int y, int w, int h)
{
    if (cls == 0) return;
    UBYTE pen = val_pen[cls];
    for (int j = 0; j < h && y + j < MV_H; j++)
        for (int i = 0; i < w && x + i < MV_W; i++)
            if (((x + i + y + j) & 1) == 0) mapbuf[(y + j) * MV_W + x + i] = pen;
}

static void overlay_2x2(Byte *const *arr, int bias)
{
    for (int x = 0; x < HWLDX; x++)
        for (int y = 0; y < HWLDY; y++) rect(ci(bias + arr[x][y]), x * 6, y * 6, 6, 6);
}

static void overlay_8x8(const short *arr, int stride_y)
{
    for (int x = 0; x < SmX; x++)
        for (int y = 0; y < SmY; y++) rect(ci(arr[x * stride_y + y]), x * 24, y * 24, 24, 24);
}

void map_refresh(void)
{
    if (!smalltiles) return;
    switch (map_mode) {
    case 4: draw_power(); return;
    case 5: case 8: draw_tiles(5); break;
    case 0: case 1: case 2: case 3: draw_tiles(map_mode); return;
    default: draw_tiles(0);
    }
    switch (map_mode) {
    case 6:  overlay_2x2(PopDensity, 0); break;
    case 7:                                                   /* growth: plus / minus classes */
        for (int x = 0; x < SmX; x++)
            for (int y = 0; y < SmY; y++) {
                int z = RateOGMem[x][y], v = 0;
                if (z > 100) v = 6; else if (z > 20) v = 5; else if (z < -100) v = 8; else if (z < -20) v = 7;
                rect(v, x * 24, y * 24, 24, 24);
            }
        break;
    case 8:  overlay_2x2(TrfDensity, 0); break;
    case 9:  overlay_2x2(PollutionMem, 10); break;
    case 10: overlay_2x2(CrimeMem, 0); break;
    case 11: overlay_2x2(LandValueMem, 0); break;
    case 12: overlay_8x8((const short *)FireRate, SmY); break;
    case 13: overlay_8x8((const short *)PoliceMapEffect, SmY); break;
    }
}

void map_blit(UBYTE *fb, int stride, int x0, int y0, int view_x, int view_y, int cols, int rows)
{
    if (!smalltiles) return;
    for (int y = 0; y < MV_H; y++) memcpy(fb + (y0 + y) * stride + x0, mapbuf + y * MV_W, MV_W);
    /* frame and the part of the city visible in the main view */
    UBYTE c = PEN_TEXT;
    int vx = x0 + view_x * MAP_PX, vy = y0 + view_y * MAP_PX, vw = cols * MAP_PX, vh = rows * MAP_PX;
    for (int i = 0; i < vw; i++) { fb[vy * stride + vx + i] = c; fb[(vy + vh - 1) * stride + vx + i] = c; }
    for (int j = 0; j < vh; j++) { fb[(vy + j) * stride + vx] = c; fb[(vy + j) * stride + vx + vw - 1] = c; }
    for (int i = -1; i <= MV_W; i++) { fb[(y0 - 1) * stride + x0 + i] = c; fb[(y0 + MV_H) * stride + x0 + i] = c; }
    for (int j = -1; j <= MV_H; j++) { fb[(y0 + j) * stride + x0 - 1] = c; fb[(y0 + j) * stride + x0 + MV_W] = c; }
}

int map_hit(int x, int y, int x0, int y0, int *tx, int *ty)
{
    if (x < x0 || y < y0 || x >= x0 + MV_W || y >= y0 + MV_H) return 0;
    *tx = (x - x0) / MAP_PX;
    *ty = (y - y0) / MAP_PX;
    return 1;
}

const UBYTE *map_buffer(void) { return mapbuf; }   /* for the headless test */
