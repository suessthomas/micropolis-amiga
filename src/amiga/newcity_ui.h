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
    void (*live)(void *v);                      /* settings_dialog: the values as they are now (struct settings), at every change and 10 times a second;
                                                   it may correct v->output (an AHI unit that cannot be opened) */
    void (*tick)(void);                         /* budget_dialog: 10 times a second (the ambient sounds keep playing) */
    void (*step)(void *v, int row, int delta);  /* budget_dialog: a - or + button (row 0 tax, 1 road, 2 fire, 3 police); refills v (struct budget_view) */
};

int  newcity_dialog(struct Window *parent, struct newcity *nc, const struct newcity_hooks *h);   /* 1 = take this map, 0 = cancel, -1 = no window */
void newcity_apply_terrain(const int terrain[NC_SETTINGS]);    /* TreeLevel, LakeLevel, CurveLevel, CreateIsland from the presets */
int  newcity_presets(int setting);                              /* number of presets of a setting (to check values from the prefs) */
unsigned long newcity_map_sum(void);                            /* checksum of Map */
int  list_dialog(struct Window *parent, const char *title, const char *text, const char *const *items, int n, int sel,
                 const char *ok, const struct newcity_hooks *h);   /* a list to pick one entry from: its index, -2 = cancel, -1 = no window */
int  scenario_dialog(struct Window *parent, const struct newcity_hooks *h);   /* the "Play scenario" window: 1..8, 0 = cancel, -1 = no window */

/* the settings window (Options > Settings...): everything that used to be in the Options submenus, the animations and
 * icons of the Display menu and the sound window, in five groups; the caller applies what changed */
enum { ST_BULLDOZE, ST_BUDGET, ST_DISASTERS, ST_MSGS, ST_NOTICES, ST_AUTOGO, ST_STARTMENU, ST_ASKMODE,
       ST_SETICONS, ST_CLASSIC, ST_ANIM, ST_WORLD, ST_SOUND, ST_AMBIENT, ST_SPEAK, ST_N };
struct settings {
    UBYTE on[ST_N];                             /* the switches */
    int level, lang, tileset, output;           /* cycle gadgets: index into the labels below */
    int fxvol, ambvol;                          /* 0..100 */
    const char *const *lang_labels;             /* NULL-terminated */
    const char *const *set_labels;              /* "Micropolis" and the graphics sets, NULL-terminated */
    const char *const *out_labels;              /* system and AHI units, NULL-terminated */
};
int  settings_dialog(struct Window *parent, struct settings *st, const struct newcity_hooks *h);   /* 1 = OK, 0 = cancel, -1 = no window */

/* the budget window: the year's figures at the top (fixed), tax and funds with - and + below (they act at once through
 * the step hook), the auto budget switch; Continue (Return, close gadget) 1, Cancel (Esc) 0 */
struct budget_view {
    int year;                                   /* the year of the figures, 0 = none yet */
    char collected[24], paid[24], flow[24], current[24];
    int flow_sign;                              /* -1 loss (red), 0, 1 gain (green) */
    int tax, pct[3];                            /* tax rate; road, fire, police fund in percent */
    char want[3][24], got[3][24];               /* what each fund needs and what it gets at its percentage */
    int autob;                                  /* Auto Budget */
    int pen_field, pen_text, pen_red, pen_green;   /* screen pens of the dark value fields (the game's colours on this screen) */
};
int  budget_dialog(struct Window *parent, struct budget_view *b, const struct newcity_hooks *h);
#endif
