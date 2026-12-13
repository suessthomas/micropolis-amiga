#ifndef TILESET_H
#define TILESET_H
/* Graphics sets of the original SimCity for the Amiga ("SimCity Graphics Set 1 & 2": Ancient Asia, Medieval Times, Wild West,
 * Future USA, Future Europe, Moon Colony, and the original graphics of the game). Micropolis does not ship them: the user
 * imports them from their own disks. An imported set is a file PROGDIR:gfx/<name>.mts (see tileset.c); the game shows its
 * 960 tiles of 8 x 8 pixels doubled to 16 x 16, with its 64 colours in the palette entries TS_PEN0 .. TS_PEN0 + 63. */
#include <exec/types.h>

#define TS_MAX 12                                   /* sets listed in the menu */
#define TS_PEN0 128                                 /* palette entries 128..191: the colours of the set in use */
#define TS_COLORS 64
#define TS_ICONS 32                                 /* type of the tool icons among the objects (0..13, see tileset.c) */

int  tileset_scan(void);                            /* reads the list of PROGDIR:gfx/#?.mts; returns the number of sets */
int  tileset_count(void);
const char *tileset_name(int i);                    /* "Moon Colony" */
const char *tileset_file(int i);                    /* "Moon_Colony" (the name in the preferences) */
int  tileset_find(const char *file);                /* index of a set by its file name, -1 if not there */
int  tileset_load(int i, UBYTE *tiles, UBYTE *palette, UBYTE **objects);   /* 960 x 16 x 16 pens into tiles, its colours into
                                                    palette, its moving objects (or NULL) into *objects in the format of
                                                    res/objects.bin, doubled (free with FreeVec); 1 = ok */
int  tileset_import(const char *path, char *msg, int msglen);   /* imports every set in the drawer of this file; returns how many */
/* the tile template (Options > Graphics set > Save tile template): pos[n] = column and row of tile n, 32 columns; returns
 * the number of rows */
int tileset_tpl_layout(unsigned char pos[][2]);
extern int tileset_prefer16;                        /* set by main.c: 1 on a 16 colour screen, the ECS version of a pair is loaded */
int tileset_is_pair(int i);                         /* set i has an ECS and an AGA/RTG version */
int tileset_delete(int i);                          /* deletes the file(s) of set i from PROGDIR:gfx; returns how many; tileset_scan() after it */
int tileset_loaded_ecs(void);                       /* the set loaded last is an ECS version (16 colours, MTSE) */
/* reading a painted template back in: name and file of the new set, then the reading (TT_OK or what was wrong) */
enum { TT_OK, TT_READ, TT_NOTILBM, TT_SIZE, TT_FORMAT, TT_COLOURS, TT_MEMORY, TT_WRITE };
void tileset_template_target(const char *path, char *name, int namelen, char *out, int outlen);
int tileset_read_template(const char *path, const char *name, const char *out);
#endif
