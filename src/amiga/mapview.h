#ifndef MAPVIEW_H
#define MAPVIEW_H
#include <exec/types.h>
#define MAP_PX 3                                   /* pixels per tile */
#define MV_W  (120 * MAP_PX)
#define MV_H  (100 * MAP_PX)
extern int map_visible;
extern int map_mode;                               /* index into map_modes[] */
extern const char *const map_names[];
#define MAP_MODES 14
int  map_load(void);                               /* res/tilessm.bin */
void map_free(void);
void map_from_tiles(const UBYTE *tiles);          /* small tiles from the 16 x 16 tiles of a graphics set */                               /* at exit */
void map_refresh(void);                            /* redraw the map bitmap from the simulation */
void map_blit(UBYTE *fb, int stride, int x0, int y0, int view_x, int view_y, int cols, int rows);
int  map_hit(int x, int y, int x0, int y0, int *tx, int *ty);   /* pixel -> tile if inside the map */
const UBYTE *map_buffer(void);
#define MINI_VIEWS 6
extern int mini_view;                              /* the mini map's view: 0 problems, 1 zones, 2 traffic, 3 pollution, 4 crime, 5 land value */
extern const char *const mini_names[MINI_VIEWS];
int  map_mini(UBYTE *dst, int stride, int step, int blink);   /* the mini map: one pixel per step x step tiles; returns the number of problems (view 0), blink = draw their marks */
void map_preview(UBYTE *buf, int stride, int px);   /* the terrain only, px pixels per tile (New City window) */
void map_preview_of(const short *m, UBYTE *buf, int stride, int px);   /* the same of a map m[WORLD_X][WORLD_Y] (scenario window) */
#endif
