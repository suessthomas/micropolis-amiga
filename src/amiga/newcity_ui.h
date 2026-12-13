#ifndef NEWCITY_UI_H
#define NEWCITY_UI_H
/* The "New City" window (GadTools): name, difficulty, terrain settings and a preview of the map. */
#include <exec/types.h>
#include <intuition/intuition.h>

#define NC_NAME_LEN 19                          /* 18 characters + 0: the status line has room for 18 */
#define NC_SETTINGS 4                           /* trees, lakes, rivers, island */

struct newcity {
    char name[NC_NAME_LEN];
    int level;                                  /* 0 easy, 1 medium, 2 hard */
    int terrain[NC_SETTINGS];                   /* preset index of each setting, 0 = random as in the original */
    int seed;                                   /* GenerateMap(seed) with map_terrain gives the map of the preview */
    int map_terrain[NC_SETTINGS];               /* the settings the preview was made with (terrain may have changed since) */
    unsigned long sum;                          /* checksum of the previewed map (newcity_map_sum) */
};

struct newcity_hooks {
    void (*refresh)(void);                      /* draw the game windows that were uncovered (their messages wait on the shared port) */
    ULONG shared_sigs;                          /* the signal of that port */
    void (*blit)(UBYTE *buf, int stride, struct RastPort *rp, int dx, int dy, int w, int h);   /* chunky pens -> window */
    void (*test_shot)(const char *what);        /* test mode: called when a window is complete, then the dialog answers itself */
    int answer_self;                            /* test mode without a picture: list_dialog answers with the preselected entry */
};

int  newcity_dialog(struct Window *parent, struct newcity *nc, const struct newcity_hooks *h);   /* 1 = take this map, 0 = cancel, -1 = no window */
void newcity_apply_terrain(const int terrain[NC_SETTINGS]);    /* TreeLevel, LakeLevel, CurveLevel, CreateIsland from the presets */
int  newcity_presets(int setting);                              /* number of presets of a setting (to check values from the prefs) */
unsigned long newcity_map_sum(void);                            /* checksum of Map */
int  list_dialog(struct Window *parent, const char *title, const char *text, const char *const *items, int n, int sel,
                 const char *ok, const struct newcity_hooks *h);   /* a list to pick one entry from: its index, -2 = cancel, -1 = no window */
int  scenario_dialog(struct Window *parent, const struct newcity_hooks *h);   /* the "Play scenario" window: 1..8, 0 = cancel, -1 = no window */
#endif
