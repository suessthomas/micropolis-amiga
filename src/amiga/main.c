/* Micropolis for AmigaOS: Intuition/cybergraphics (RTG) frontend for the simulation core.
 * Milestone 3: map view with scrolling, animated tiles, sprites, status line, speed control. */
/* sim.h declares a GetSprite() that clashes with graphics.library's */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#include "stack.h"
#include "budget_ui.h"
#include "mapview.h"
#include "newcity_ui.h"
#include "tileset.h"
#include "iff_ilbm.h"
#include "notice_ui.h"
#include "eval_ui.h"
#include "query_ui.h"
#include "panel_look.h"
#include "graph_ui.h"
#include "gfx.h"
#include "sound.h"
#include "undo.h"
#include "simcity_import.h"
#include "coast.h"
#include "wind.h"
#include "l10n.h"
#undef GetSprite
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <cybergraphx/cybergraphics.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/preferences.h>
#include <proto/graphics.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include <proto/cybergraphics.h>
#include <proto/Picasso96.h>
#include <proto/icon.h>
#include <proto/keymap.h>
#include <devices/timer.h>
#define TimerBase mp_timer_base                   /* our own base for ReadEClock(); the C library has its own timer */
#include <proto/timer.h>
#include <libraries/amigaguide.h>
#include <proto/amigaguide.h>
#include <devices/inputevent.h>
#include <utility/hooks.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <graphics/clip.h>
#include <graphics/layers.h>
#include "c2p.h"
#include "version.h"
#include "buildinfo.h"
static const char verstag[] __attribute__((used)) = "$VER: Micropolis " VERSION " (" VER_DATE ")";

struct Library *CyberGfxBase;
struct Library *P96Base;                       /* Picasso96API.library: only for BLIT=p96 and the atlas check */
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *GadToolsBase;
struct Library *AslBase;
struct Library *IconBase;
struct Library *KeymapBase;
struct Library *AmigaGuideBase;
static APTR guide_handle;
static char guide_path[200];                       /* open help document */

/* Screen size: 640x480 by default, up to MAX_W x MAX_H (ToolType SIZE=800x600, or MODE=ASK for a mode requester).
 * The tile view fills the screen, so a bigger screen shows more of the city. */
#define MAX_W 800                       /* largest picture: 800x600 (the useful range on RTG cards and emulators) */
#define MAX_H 600
static int scr_w = 640, scr_h = 480;
#define SCR_W scr_w
#define SCR_H scr_h
#define BAR_H 21                       /* status bar on top (#49): grey, with dark fields for name, message and time and the undo/redo buttons, its last row a dark line above the map; 21 = what was left below the map at 640x480, so the map keeps its rows */
#define TB_W 144                       /* tool palette on the left */
#define TB_UP 14                       /* the icons start this much higher than in the original palette (the label above them sits closer to the top, #49) */
#define TB_LABEL_H 40                  /* height of the label (name and cost) above the icons */
#define MAX_COLS ((MAX_W - TB_W) / 16)
#define MAX_ROWS ((MAX_H - BAR_H) / 16)
static int view_cols = 35, view_rows = 28;
#define VIEW_COLS view_cols            /* tiles visible: (SCR_W - TB_W) / 16 */
#define VIEW_ROWS view_rows


void app_log(const char *msg);
static int debug_log;                  /* DEBUG tooltype / argument: write micropolis.log */
static void logmsg(const char *msg) { app_log(msg); }
static void logmsg_t(const char *msg)   /* with the time since the first such line, in seconds */
{
    static struct timeval t0; struct timeval t; char b[200];
    if (!debug_log) return;
    gettimeofday(&t, NULL); if (!t0.tv_sec) t0 = t;
    sprintf(b, "%4ld.%02ld %.180s", (long)(t.tv_sec - t0.tv_sec - (t.tv_usec < t0.tv_usec)), (long)(((t.tv_usec - t0.tv_usec + 1000000L) % 1000000L) / 10000), msg);
    app_log(b);
}
static int log_startup = 1;                 /* until the first picture: every log line with the time since the first one (ms) */
void app_log(const char *msg)   /* progress log: when started from the Workbench there is no console */
{
    if (!debug_log) return;
    FILE *f = fopen("PROGDIR:micropolis.log", "a");
    if (f) {
        if (log_startup) {
            static struct timeval t0;
            struct timeval t;
            gettimeofday(&t, NULL); if (!t0.tv_sec) t0 = t;
            fprintf(f, "[%5ld ms] ", (long)((t.tv_sec - t0.tv_sec) * 1000L + (t.tv_usec - t0.tv_usec) / 1000));
        }
        fputs(msg, f); fputc(10, f); fclose(f);
    }
}

/* ---------- preferences: screen mode ----------
 * Default: ask for the RTG screen mode at every start. After choosing one the user can say "always use it"; the
 * choice is saved in ENVARC:Micropolis.prefs (and ENV:), and Project > Settings... > "Ask for screen mode"
 * switches asking on again. */
static int pref_ask = 1;
static ULONG pref_mode = 0xffffffffUL;          /* remembered RTG mode id, picture size and depth */
static int pref_w, pref_h, pref_depth;
static int pref_level;                          /* difficulty 0 easy, 1 medium, 2 hard */
static char pref_tileset[32];                   /* the graphics set in use (its file name in PROGDIR:gfx), "" = Micropolis */
static int pref_terrain[NC_SETTINGS];           /* New City: the terrain presets (trees, lakes, rivers, island), 0 = random */
enum { O_BULLDOZE, O_BUDGET, O_DISASTERS, O_SOUND, O_AUTOGO, O_ANIM, O_MSGS, O_NOTICES, O_SPEAK, O_STARTMENU, O_CLASSIC, O_AMBIENT, O_WORLD, O_SETICONS, N_OPT };
static int classic_icons;                        /* 1 = the original tool palette pictures, 0 = the uniform 32x32 set */
static int set_icons;                            /* 1 = the tool icons of the graphics set in use (if it has them) */
static int start_pending;
static int city_given;                          /* a city was named on the command line or with the CITY tooltype */
static int refresh_full;                   /* the next window refresh must be followed by a complete redraw (the picture changed while a requester covered it) */
static int start_menu = 1;                       /* ask what to start with: new city, load, scenario */
static const char *const opt_key[N_OPT] = { "AUTOBULLDOZE", "AUTOBUDGET", "DISASTERS", "SOUND", "AUTOGOTO", "ANIMATION", "MESSAGES", "MESSAGEWINDOWS", "SPEAKTOOLS", "STARTMENU", "CLASSICICONS", "AMBIENT", "WORLDANIM", "SETICONS" };
static int tileset_on;                          /* an imported graphics set is shown (no surf and wind: they are drawn for the Micropolis tiles) */
static int tileset_cur = -1;                    /* its index in tileset.c's list, -1 = Micropolis */
static int world_anim = 1;                       /* surf along the coasts and gusts of wind over woods (the 'city' animation of cars and smoke is the core's DoAnimation) */
static int pref_opt[N_OPT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };     /* -1 = not saved yet: keep the default */
static int pref_fxvol = -1, pref_ambvol = -1, pref_sndout;      /* volumes and output of the sound settings (-1 = default) */
static char pref_lang[24];                       /* "" = the system's preferred language, else "english" "deutsch" "polski" */
static char arg_lang[24];                        /* lang= argument or LANGUAGE tooltype: wins over the preferences */
#define N_WINPOS 6                              /* NPANELS (a WIN6 line of the former sound window is dropped) */
static int pref_wx[N_WINPOS] = { -1, -1, -1, -1, -1, -1 }, pref_wy[N_WINPOS] = { -1, -1, -1, -1, -1, -1 };   /* remembered window positions */
int ambient_on = 1;                              /* background sounds that follow the visible part of the map (Settings) */
int speak_tools;                                 /* spoken tool names when a tool is chosen (Settings) */
static int opt_get(int o)
{
    switch (o) {
    case O_BULLDOZE: return autoBulldoze;  case O_BUDGET: return autoBudget;  case O_DISASTERS: return !NoDisasters;
    case O_SOUND: return UserSoundOn;      case O_AUTOGO: return autoGo;      case O_ANIM: return DoAnimation;
    case O_MSGS: return DoMessages;        case O_SPEAK: return speak_tools;   case O_STARTMENU: return start_menu;   case O_CLASSIC: return classic_icons;   case O_AMBIENT: return ambient_on;   case O_WORLD: return world_anim;   case O_SETICONS: return set_icons;   default: return DoNotices;
    }
}
static void opt_set(int o, int v)
{
    switch (o) {
    case O_BULLDOZE: autoBulldoze = v; break;  case O_BUDGET: autoBudget = v; break;  case O_DISASTERS: NoDisasters = !v; break;
    case O_SOUND: UserSoundOn = v; break;      case O_AUTOGO: autoGo = v; break;      case O_ANIM: DoAnimation = v; break;
    case O_MSGS: DoMessages = v; break;        case O_SPEAK: speak_tools = v; break;   case O_STARTMENU: start_menu = v; break;   case O_CLASSIC: classic_icons = v; break;   case O_AMBIENT: ambient_on = v; break;   case O_WORLD: world_anim = v; break;   case O_SETICONS: set_icons = v; break;   default: DoNotices = v; break;
    }
}

static void prefs_load(void)
{
    static const char *const files[] = { "ENV:Micropolis.prefs", "ENVARC:Micropolis.prefs", "PROGDIR:Micropolis.prefs" };
    for (int i = 0; i < 3; i++) {
        FILE *f = fopen(files[i], "r");
        char line[80];
        if (!f) continue;
        while (fgets(line, sizeof line, f)) {
            unsigned long m;
            if (!strncmp(line, "ASK=", 4)) pref_ask = atoi(line + 4);
            else if (sscanf(line, "MODE=%lx", &m) == 1) pref_mode = (ULONG)m;
            else if (!strncmp(line, "SIZE=", 5)) sscanf(line + 5, "%dx%d", &pref_w, &pref_h);
            else if (!strncmp(line, "DEPTH=", 6)) pref_depth = atoi(line + 6);
            else if (!strncmp(line, "LANGUAGE=", 9)) { snprintf(pref_lang, sizeof pref_lang, "%.*s", (int)strcspn(line + 9, "\r\n"), line + 9); }
            else if (!strncmp(line, "MINIVIEW=", 9)) { mini_view = atoi(line + 9); if (mini_view < 0 || mini_view >= MINI_VIEWS) mini_view = 0; }
            else if (!strncmp(line, "SOUNDOUT=", 9)) { pref_sndout = atoi(line + 9); if (pref_sndout < 0 || pref_sndout > 4) pref_sndout = 0; }
            else if (!strncmp(line, "SFXVOL=", 7)) { pref_fxvol = atoi(line + 7); if (pref_fxvol < 0 || pref_fxvol > 100) pref_fxvol = -1; }
            else if (!strncmp(line, "AMBVOL=", 7)) { pref_ambvol = atoi(line + 7); if (pref_ambvol < 0 || pref_ambvol > 100) pref_ambvol = -1; }
            else if (!strncmp(line, "WIN", 3) && line[3] >= '0' && line[3] < '0' + N_WINPOS && line[4] == '=') {
                int x, y;
                if (sscanf(line + 5, "%d,%d", &x, &y) == 2) { pref_wx[line[3] - '0'] = x; pref_wy[line[3] - '0'] = y; }
            }
            else {
                int o;
                for (o = 0; o < N_OPT; o++) { size_t n = strlen(opt_key[o]); if (!strncmp(line, opt_key[o], n) && line[n] == '=') { pref_opt[o] = atoi(line + n + 1) ? 1 : 0; break; } }
                if (o < N_OPT) continue;
            }
            if (!strncmp(line, "TILESET=", 8)) snprintf(pref_tileset, sizeof pref_tileset, "%.*s", (int)strcspn(line + 8, "\r\n"), line + 8);
            if (!strncmp(line, "TERRAIN=", 8)) {
                int v[NC_SETTINGS];
                if (sscanf(line + 8, "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]) == NC_SETTINGS)
                    for (int k = 0; k < NC_SETTINGS; k++) pref_terrain[k] = v[k] >= 0 && v[k] < newcity_presets(k) ? v[k] : 0;
            }
            if (!strncmp(line, "LEVEL=", 6)) { pref_level = atoi(line + 6); if (pref_level < 0 || pref_level > 2) pref_level = 0; }
        }
        fclose(f);
        return;
    }
}

static void prefs_save(void)
{
    static const char *const files[] = { "ENVARC:Micropolis.prefs", "ENV:Micropolis.prefs" };
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(files[i], "w");
        if (!f) continue;
        fprintf(f, "ASK=%d\nMODE=%lx\nSIZE=%dx%d\nDEPTH=%d\nLEVEL=%d\n", pref_ask, (unsigned long)pref_mode, pref_w, pref_h, pref_depth, pref_level);
        for (int o = 0; o < N_OPT; o++) fprintf(f, "%s=%d\n", opt_key[o], pref_opt[o] >= 0 ? pref_opt[o] : opt_get(o));
        fprintf(f, "SFXVOL=%d\nAMBVOL=%d\nSOUNDOUT=%d\n", sound_fx_vol, sound_amb_vol, sound_output);
        fprintf(f, "LANGUAGE=%s\n", pref_lang);
        fprintf(f, "MINIVIEW=%d\n", mini_view);
        fprintf(f, "TILESET=%s\n", pref_tileset);
        fprintf(f, "TERRAIN=%d,%d,%d,%d\n", pref_terrain[0], pref_terrain[1], pref_terrain[2], pref_terrain[3]);
        for (int i = 0; i < N_WINPOS; i++) if (pref_wx[i] >= 0) fprintf(f, "WIN%d=%d,%d\n", i, pref_wx[i], pref_wy[i]);
        fclose(f);
    }
}

static UBYTE *tiles;                   /* 960 * 256 palette indices */
static UBYTE *objects;                 /* objects.bin */
static UBYTE *set_objects;             /* the moving objects of the graphics set in use (same format, NULL: none) */
static UBYTE *fb;                      /* SCR_W x SCR_H chunky frame buffer */
static UBYTE palette[256 * 3];

static int view_x, view_y;             /* top-left tile of the view */
static char status_date[32] = "", status_funds[48] = "", status_msg[96] = "";
extern int sim_loops;
extern short Fcycle, Scycle;                    /* core: phase and cycle counters (for the DEBUG log) */
int SimFrame(void);                            /* core (s_sim.c, w_sprite.c): the two halves of sim_loop() */
int MoveObjects(void);
static long clean_time;                    /* CityTime when the city was loaded, created or saved */
static int tool_used;                      /* a building tool was used since then */
static int menu_sync_pending;              /* set by UISetOptions / UISetGameLevel: the menu check marks must follow the game state */
static int save_state;                     /* 1 = the core saved the city, 2 = it could not (save_msg) */
static char save_msg[300];
static int dirty = 1;
static int toolbar_dirty_ext;              /* set by ui_update_heads(), picked up by the renderer */
static int map_dirty = 1;
static int budget_none, budget_dirty, notice_dirty = 1, eval_dirty = 1, graph_dirty = 1, query_dirty = 1;
static int query_visible;
static char query_f[6][24];                /* zone, density, value, crime, pollution, growth of the queried tile */   /* a panel must be redrawn */
static int demand_r, demand_c, demand_i, demand_dirty = 1;   /* -15..15, from "UISetDemand" */
static void clamp_view(void);

static SimView editor;                 /* the core's tools take a SimView; only tool_state/last_x/y are used */
static int hover_x = -1, hover_y = -1; /* tile under the mouse, -1 = none */
static int dragging;
static int drag_x, drag_y;                 /* where the tool was last dragged (world pixels) */
static void end_drag(void)                 /* the button went up somewhere else (a window opened over the map): finish the line where it was, do not let it follow the mouse */
{
    if (dragging) { ToolUp(&editor, drag_x, drag_y); undo_commit(); dragging = 0; }
}
static int map_drag;
static int sound_ui_ready;                /* set when the main loop runs: UI sounds (tool select, speed) only from then on */
static int shake_frames, shake_bx, shake_by;   /* earthquake: the view jitters by a tile for about a second */
static int dbg_hoverwalk;               /* test option hoverwalk: the tool under the mouse changes every frame */
static int dbg_about, dbg_det;                 /* test options: keep the About box open / deterministic picture (no blinking, no animation, no ambient sound) */
static int dbg_shot;                        /* test option shot: write the screen as it is shown at exit (see screen_shot) */
static int dbg_newcity_test;                /* test option newcitytest: the New City window answers itself, screen pictures next to the dump */
static char dbg_dump[120];                  /* test option dump=PATH: write the frame buffer and the panel scratch buffer at exit */
static int dbg_load_loops; static char dbg_load_path[128];   /* test option load=SECONDS,FILE: load a city as "Load City" does */
static int dbg_quit_loops;                 /* test option quit=N: leave the game after N seconds (checks the clean shutdown) */
static int dbg_scroll;                  /* test option scroll=N: scroll N tiles (x and y), then stop */
static int debug_show;                  /* test option show=eval|graph: keep messages away so the panel can be photographed */
static const int panning = 0;            /* (right button is the menu button now) */
static int mouse_x = -1, mouse_y = -1;   /* last window position, for edge scrolling */
static int edge_on, edge_n;               /* the mouse is at an edge: since when (edge_t0), tiles moved since then */
static struct timeval edge_t0;
static int key_held, key_dx, key_dy, key_n;  /* a scroll key (cursor keys, W A S D) held down: its raw code and direction */
static struct timeval key_t0, key_last;      /* when it went down, when it was last seen (key down or keyboard repeat) */

/* Both kinds of scrolling speed up alike, by time, not by pictures: after a short wait 8 tiles per second, after 0.9 s 16,
 * after 1.8 s 40. A slow machine moves several tiles in one picture and gets there as fast as a quick one (up to 0.8.20 it
 * was a tile every 4th, every 2nd picture ..., which on an A500 with 8 pictures per second was only 2 tiles per second).
 * At most 6 tiles per picture: further steps cannot move the picture on the screen and need a full redraw. */
#define SCROLL_MAX_STEP 6
static int scroll_accel(long ms, int *n)       /* tiles to move in this picture; *n: tiles moved since the start */
{
    long milli, due;                           /* thousandths of a tile that should have been moved by now */
    int step;
    if (ms < 300) return 0;
    if (ms < 900) milli = (ms - 300) * 8;
    else if (ms < 1800) milli = 600 * 8 + (ms - 900) * 16;
    else milli = 600 * 8 + 900 * 16 + (ms - 1800) * 40;
    due = milli / 1000 + 1;                    /* +1: the first tile right after the wait */
    step = (int)(due - *n);
    if (step <= 0) return 0;
    *n = (int)due;                             /* too far behind: the rest is dropped, so that it does not race afterwards */
    return step > SCROLL_MAX_STEP ? SCROLL_MAX_STEP : step;
}
#define NTOOLS 18
static UBYTE *toolicons2;              /* toolicons2.bin: uniform 32x32 set (colours from pen 48 up) */
static int toolicons2_n, toolicons2_t;
static int dem_3d;                    /* demand bars with lighter and darker edges (palette PEN_DEM_HI/LO) */
static UBYTE *toolicons;               /* toolicons.bin: the original's tool palette pictures (normal and highlighted) */
static const struct { const char *name; int cost; short x, y; } tooldef[NTOOLS] = {   /* indexed by tool state; positions as in the original palette */
    { N_("Residential"), 100, 13, 58 },  { N_("Commercial"), 100, 51, 58 },   { N_("Industrial"), 100, 89, 58 },
    { N_("Fire Station"), 500, 13, 112 }, { N_("Query"), 0, 51, 112 },        { N_("Police Station"), 500, 89, 112 },
    { N_("Wire"), 5, 32, 150 },          { N_("Bulldozer"), 1, 70, 150 },
    { N_("Rail"), 20, 10, 188 },         { N_("Road"), 10, 70, 188 },
    { N_("Chalk"), 0, 32, 216 },         { N_("Eraser"), 0, 70, 216 },
    { N_("Stadium"), 5000, 5, 254 },     { N_("Park"), 10, 51, 254 },         { N_("Seaport"), 3000, 89, 254 },
    { N_("Coal Power"), 3000, 5, 300 },  { N_("Nuclear Power"), 5000, 89, 300 }, { N_("Airport"), 10000, 47, 300 },   /* 42 x 42 between the power plants (the original's 58 x 58 icon at 39, 346): room for the mini map */
};

/* ---------- notifications from the simulation core (see ui_core.c) ---------- */
static void copy_braced(char *dst, size_t n, const char *s)
{
    const char *b = strchr(s, '{');
    const char *e = b ? strchr(b, '}') : NULL;
    if (!b || !e) return;
    size_t len = (size_t)(e - b - 1);
    if (len >= n) len = n - 1;
    memcpy(dst, b + 1, len);
    dst[len] = 0;
}

/* the bulldozer rumbles like in the original (micropolis.tcl: Rumble when the button goes down and for every field it
 * clears). While dragging the core reports many fields in a row: a new rumble only when the last one (0.27 s) is
 * surely over. 270 ms was too tight: the sound starts a little after the request, so a new one could still cut off
 * (sound.datatype restarts the same object) or overlap (AHI mixes both) the end of the last one, and it crackled
 * when the button was held and released often. A gap of 80 ms keeps the rhythm of the original. */
static void dozer_sound(void)
{
    static struct timeval last;
    struct timeval t;
    long ms;
    if (!UserSoundOn || !SimMetaSpeed) return;              /* silent when sound is off and at the speed "Pause" */
    gettimeofday(&t, NULL);
    ms = (long)(t.tv_sec - last.tv_sec) * 1000L + (long)(t.tv_usec - last.tv_usec) / 1000L;
    if (last.tv_sec && ms >= 0 && ms < 350) return;
    last = t;
    sound_play("rumble");
}

int ui_eval(const char *cmd)
{
    if (!strncmp(cmd, "UISetDate ", 10))         {
        copy_braced(status_date, sizeof status_date, cmd); dirty = 1;
        if (strlen(status_date) > 3) {                                    /* "Jan 2003": the month names are translated */
            char mon[4], rest[32];
            memcpy(mon, status_date, 3); mon[3] = 0;
            strcpy(rest, status_date + 3);
            snprintf(status_date, sizeof status_date, "%.5s%.26s", T(mon), rest);   /* "Jan 2003" fits easily */
        }
    }
    else if (!strncmp(cmd, "UISetFunds ", 11))   {
        copy_braced(status_funds, sizeof status_funds, cmd); dirty = 1;
        if (!strncmp(status_funds, "Funds:", 6)) { char rest[48]; strcpy(rest, status_funds + 6); snprintf(status_funds, sizeof status_funds, "%s%s", T("Funds:"), rest); }   /* "Funds: $1,000" */
    }
    else if (!strncmp(cmd, "UIShowZoneStatus ", 17)) {
        const char *q = cmd;
        for (int i = 0; i < 6; i++) {
            query_f[i][0] = 0;
            if (!(q = strchr(q, '{'))) break;
            copy_braced(query_f[i], sizeof query_f[i], q);
            if (!(q = strchr(q, '}'))) break;
        }
        query_visible = 1; query_dirty = 1; dirty = 1;
    }
    else if (!strncmp(cmd, "UISetEvaluation ", 16))  { eval_set(cmd); eval_dirty = 1; dirty = 1; }
    else if (!strncmp(cmd, "UISetOptions ", 13) || !strncmp(cmd, "UISetGameLevel ", 15)) { menu_sync_pending = 1; dirty = 1; }   /* a loaded city brings its own options and level: show them in the menu */
    else if (!strncmp(cmd, "UISetBudget ", 12))       { budget_set_totals(cmd); }
    else if (!strncmp(cmd, "UISetBudgetValues ", 18)) { budget_set_values(cmd); dirty = 1; }
    else if (!strncmp(cmd, "UIShowBudgetAndWait", 19)) { budget_show(); dirty = 1; }   /* the main loop opens the window (budget_window) */
    else if (!strncmp(cmd, "UISetDemand ", 12)) {
        int r, c, i;
        if (sscanf(cmd + 12, "%d %d %d", &r, &c, &i) == 3) { demand_r = r; demand_c = c; demand_i = i; demand_dirty = 1; dirty = 1; }
    }
    else if (!strncmp(cmd, "UIShowPicture ", 14))   { if (!debug_show && DoNotices) { notice_show(atoi(cmd + 14)); notice_dirty = 1; } dirty = 1; }
    else if (!strncmp(cmd, "UIAutoGoto ", 11)) {
        int x, y;
        if (autoGo && sscanf(cmd + 11, "%d %d", &x, &y) == 2) { view_x = x - VIEW_COLS / 2; view_y = y - VIEW_ROWS / 2; clamp_view(); dirty = 1; }
    }
    else if (!strncmp(cmd, "UILoseGame", 10))      { notice_show(200); notice_dirty = 1; dirty = 1; }
    else if (!strncmp(cmd, "UIWinGame", 9))        { notice_show(100); notice_dirty = 1; dirty = 1; }
    else if (!strncmp(cmd, "UIMakeSound ", 12) || !strncmp(cmd, "UIMakeSoundOn ", 14)) {
        const char *q = strrchr(cmd, '"');                    /* last quoted word = sound id */
        if (q) {
            const char *e = q, *b;
            for (b = e - 1; b > cmd && *b != '"'; b--) ;
            if (*b == '"' && e > b + 1 && e - b - 1 < 40) { char id[44]; memcpy(id, b + 1, e - b - 1); id[e - b - 1] = 0; if (SimMetaSpeed) sound_play(id);   /* silent at the speed "Pause" */
                if (debug_log) { char lb[80]; sprintf(lb, "sound: %s", id); logmsg(lb); } }
        }
    }
    else if (!strncmp(cmd, "UIDidToolDozr ", 14))  { dozer_sound(); }
    else if (!strncmp(cmd, "UIDidSaveCity", 13))   { save_state = 1; }
    else if (!strncmp(cmd, "UIDidntSaveCity ", 16)) { save_state = 2; copy_braced(save_msg, sizeof save_msg, cmd); }
    else if (!strncmp(cmd, "UISetSpeed ", 11))      { if (sound_ui_ready && UserSoundOn && SimMetaSpeed) sound_play("boing"); }   /* no sound when switching to "Pause" */
    else if (!strncmp(cmd, "UISetMessage ", 13)) { if (DoMessages) { char m[200]; m[0] = 0; copy_braced(m, sizeof m, cmd); strncpy(status_msg, T(m), sizeof status_msg - 1); status_msg[sizeof status_msg - 1] = 0; } dirty = 1; }
    return 0;
}
void ui_invalidate(int what) { dirty = 1; }
void ui_flush(void) {}
void ui_update_heads(void) { toolbar_dirty_ext = 1; dirty = 1; }   /* the core changed the tool (keyboard shortcut) */

/* ---------- assets ---------- */
static UBYTE *load_file(const char *name, ULONG *size)
{
    BPTR f = Open((CONST_STRPTR)name, MODE_OLDFILE);
    if (!f) return NULL;
    Seek(f, 0, OFFSET_END);
    LONG len = Seek(f, 0, OFFSET_BEGINNING);
    UBYTE *buf = AllocVec(len, MEMF_ANY);
    if (buf && Read(f, buf, len) != len) { FreeVec(buf); buf = NULL; }
    Close(f);
    if (size) *size = len;
    return buf;
}

static void free_assets(void)
{
    if (tiles) { FreeVec(tiles); tiles = NULL; }
    if (objects) { FreeVec(objects); objects = NULL; }
    if (set_objects) { FreeVec(set_objects); set_objects = NULL; }
    if (toolicons) { FreeVec(toolicons); toolicons = NULL; }
    if (toolicons2) { FreeVec(toolicons2); toolicons2 = NULL; }
    map_free();
    notice_free();
}

static int load_assets(void)
{
    UBYTE *pal = load_file("PROGDIR:res/palette.bin", NULL);
    tiles = load_file("PROGDIR:res/tiles.bin", NULL);
    objects = load_file("PROGDIR:res/objects.bin", NULL);
    toolicons = load_file("PROGDIR:res/toolicons.bin", NULL);
    toolicons2 = load_file("PROGDIR:res/toolicons2.bin", NULL);
    if (toolicons2) { toolicons2_n = *(UWORD *)toolicons2; toolicons2_t = *(UWORD *)(toolicons2 + 2); }
    if (!pal || !tiles || !objects) {
        char b[100];
        sprintf(b, "Assets missing: palette %s tiles %s objects %s (IoErr %ld)", pal ? "ok" : "NO", tiles ? "ok" : "NO", objects ? "ok" : "NO", (long)IoErr());
        logmsg(b);
        printf("Assets fehlen (res/*.bin)\n");
        return 0;
    }
    map_load();
    notice_load();
    memcpy(palette, pal, 256 * 3);
    coast_init(tiles, pal);
    coast_palette(palette);
    wind_init(tiles); wind_palette(palette);
    FreeVec(pal);
    if (toolicons2) for (int i = 0; i < toolicons2_n && 48 + i < 256; i++) memcpy(&palette[(48 + i) * 3], toolicons2 + 4 + i * 3, 3);
    palette[PEN_BAR * 3 + 0] = 0x20; palette[PEN_BAR * 3 + 1] = 0x28; palette[PEN_BAR * 3 + 2] = 0x50;
    palette[PEN_TEXT * 3 + 0] = 0xff; palette[PEN_TEXT * 3 + 1] = 0xff; palette[PEN_TEXT * 3 + 2] = 0xff;
    palette[PEN_SEL * 3 + 0] = 0xb0; palette[PEN_SEL * 3 + 1] = 0x60; palette[PEN_SEL * 3 + 2] = 0x20;
    {   static const UBYTE v[7][3] = { {0xbf,0xbf,0xbf}, {0xff,0xff,0x00}, {0xff,0x7f,0x00}, {0xff,0x00,0x00},
                                       {0x00,0x7f,0x00}, {0x00,0xe6,0x00}, {0x66,0x66,0xe6} };
        for (int i = 0; i < 7; i++) memcpy(&palette[(PEN_V_LGRAY + i) * 3], v[i], 3);
    }
    palette[PEN_BTN * 3 + 0] = 0x40; palette[PEN_BTN * 3 + 1] = 0x48; palette[PEN_BTN * 3 + 2] = 0x70;
    palette[PEN_GREY * 3 + 0] = 0xaa; palette[PEN_GREY * 3 + 1] = 0xaa; palette[PEN_GREY * 3 + 2] = 0xaa;
    dem_3d = !toolicons2 || 48 + toolicons2_n <= PEN_DEM_HI;   /* the edge colours of the demand bars, if the tool icons leave room */
    if (dem_3d) {
        static const UBYTE e[6][3] = { {0x90,0xff,0x90}, {0xb0,0xb0,0xff}, {0xff,0xff,0xb8},     /* lighter: R C I */
                                       {0x00,0x8c,0x00}, {0x28,0x28,0xc8}, {0xb8,0xa0,0x00} };   /* darker (C: still blue, not the bar colour, on 16 colour screens) */
        for (int i = 0; i < 6; i++) memcpy(&palette[(PEN_DEM_HI + i) * 3], e[i], 3);
    }
    /* Menus highlight by complementing the pixels: pen p becomes 255-p. Menu text (pen 0) turns into pen 255 and the grey
       menu background into pen 255-PEN_GREY, so those two must be readable colours (they were black: unreadable). */
    if (!toolicons2 || 48 + toolicons2_n <= 255 - PEN_GREY) {
        palette[(255 - PEN_GREY) * 3 + 0] = 0xff; palette[(255 - PEN_GREY) * 3 + 1] = 0xff; palette[(255 - PEN_GREY) * 3 + 2] = 0xff;
        palette[255 * 3 + 0] = 0x00; palette[255 * 3 + 1] = 0x00; palette[255 * 3 + 2] = 0x88;
    }
    return 1;
}

/* ---------- drawing ----------
 * The frame buffer fb always holds the whole picture. Each frame only the tiles whose picture changed
 * (animation, growth, blinking bolt), the areas touched by moving sprites and the cursor, and panels
 * that changed are redrawn in fb and then sent to the RTG screen as small rectangles. On a 68030 with
 * a Zorro II graphics card the bus is the bottleneck, so a full 640x480 blit per frame is far too much. */
struct rect { short x0, y0, x1, y1; };          /* inclusive, frame buffer pixels */

static short shown[MAX_ROWS][MAX_COLS];       /* tile id last drawn in each cell, -1 = unknown */
static UBYTE redraw[MAX_ROWS][MAX_COLS];
static UBYTE deco[MAX_ROWS][MAX_COLS];          /* perf log: the cell shows more than its bare tile (surf, wind, sprite, cursor, ink) */
static int full_redraw = 1;                     /* start, scroll, panel closed: redraw all cells */
static int toolbar_dirty = 1, first_present = 1, status_dirty = 1;
static int tb_label_only;                  /* only the name/cost label at the top of the palette changed (mouse over an icon): send just that part */
static int last_view_x = -1, last_view_y = -1;
#define MAX_SPR 48
static struct rect prev_spr[MAX_SPR];
static int n_prev_spr;
static struct rect prev_cursor;
static int have_prev_cursor;
static char last_line1[200];

/* performance log (DEBUG), no doubles: the ieee double library is unreliable. calls: blits of the main picture; bare: changed
 * cells that show only their tile; atlas: of those copied on the card; loops: passes of the main loop; no_wait: of those that
 * went on without waiting for the vertical blank */
static struct { long frames, tiles, bytes, render_us, sim_us, sim_steps, calls, bare, present_us, atlas, loops, no_wait; } stats;
static struct timeval stats_t0;            /* start of the current perf period */
static int dbg_vbl_always;                 /* test option vblwait: wait for the vertical blank after every pass of the main loop */

static int anim_hold, anim_slow;                  /* the animation stands still while the view scrolls (anim_hold frames); anim_slow: a slow machine, half the speed */
static int coast_tick, coast_seen;                /* animation step of the surf (145 ms each); shore tiles seen in the last picture */
static int coast_freeze = -1;                     /* debug: show this step only */

static void draw_tile(int col, int row, int tile)
{
    const UBYTE *src = tiles + tile * 256;
    UBYTE *dst = fb + (BAR_H + row * 16) * SCR_W + TB_W + col * 16;
    for (int y = 0; y < 16; y++, src += 16, dst += SCR_W)
        memcpy(dst, src, 16);
    if (world_anim && !tileset_on && coast_has(tile))                           /* surf along the shore */
        coast_draw(fb + (BAR_H + row * 16) * SCR_W + TB_W + col * 16, SCR_W, tile, (view_x + col) << 4, (view_y + row) << 4, coast_tick);
    if (world_anim && !tileset_on && wind_has(tile))                            /* gusts over the woods */
        wind_draw(fb + (BAR_H + row * 16) * SCR_W + TB_W + col * 16, SCR_W, tile, (view_x + col) << 4, (view_y + row) << 4, coast_tick);
}

/* a picture in objects.bin format: type and frame number (from 0); its pixels, NULL if it is not there */
static const UBYTE *obj_find(const UBYTE *objs, int type, int frame, int *w, int *h)
{
    UWORD n = *(const UWORD *)objs;
    const UBYTE *tab = objs + 2;
    for (UWORD i = 0; i < n; i++, tab += 8) {
        if (tab[0] != type || tab[1] != frame) continue;
        *w = tab[2]; *h = tab[3];
        return objs + *(const ULONG *)(tab + 4);
    }
    return NULL;
}

/* which picture of a graphics set shows this frame of the core (-1: none). The pictures of a set are in the order of the
 * Micropolis frames, with these differences: the train has 8 (the directions N, E, SE, NE, then S, W, NW, SW; a horse cart
 * looks different both ways), the core only 4 (N-S, E-W and the two diagonals in curves) and 5 = under the ground; the
 * direction of travel (dir: 0 N, 1 E, 2 S, 3 W, 4 none; in a curve already the new one) tells which. The tornado has 4
 * (the core 3), the explosion 13 (the core 6). */
static int set_picture(const SimSprite *s)
{
    static const UBYTE expl[6] = { 1, 3, 5, 8, 10, 12 };
    int f = s->frame - 1, d = s->dir;
    switch (s->type) {
    case TRA:
        if (f == 0) return d == 2 ? 4 : 0;
        if (f == 1) return d == 3 ? 5 : 1;
        if (f == 2) return (d == 0 || d == 3) ? 6 : 2;              /* NW-SE: from N to W or from W to N = NW */
        if (f == 3) return (d == 0 || d == 1) ? 3 : 7;              /* SW-NE */
        return -1;
    case EXP: return f < 6 ? expl[f] : -1;
    default: return f;
    }
}

/* picture of a sprite frame: size, pixels (0 = transparent) and where it sits against the position of the sprite (the
 * pictures of a graphics set are larger: centred on the Micropolis picture); NULL if unknown */
static const UBYTE *sprite_frame(const SimSprite *s, int *w, int *h, int *ox, int *oy)
{
    const UBYTE *p = s->frame ? obj_find(objects, s->type, s->frame - 1, w, h) : NULL;
    *ox = *oy = 0;
    if (p && set_objects) {
        int k = set_picture(s), sw, sh;
        const UBYTE *q = k >= 0 ? obj_find(set_objects, s->type, k, &sw, &sh) : NULL;
        if (q) { *ox = (*w - sw) / 2; *oy = (*h - sh) / 2; *w = sw; *h = sh; return q; }
    }
    return p;
}

/* Vehicles move on their own clock (OBJ_HZ steps per second, slower than the simulation clock) and are drawn between two
 * steps: each picture shows them part of the way from the last position to the current one, so they glide smoothly
 * although a step moves a train 4 and a plane 8 pixels. A jump (a new sprite, a turn at the map edge) is drawn as it is. */
#define OBJ_HZ 20
#define TILE_HZ 12                                    /* animated tiles (the traffic dots, smoke, water): own, calmer clock */
/* On a slow machine almost every animated tile changes in every picture (12 steps a second, but only a few pictures), and
 * sending them is most of the work: an A500 with a 68030 on an ECS screen drew about 170 changed cells per picture at
 * 3 pictures per second, an A2000 with a 68060 about 40 at 40 per second. So the tiles step at most every second picture's
 * worth of time: the gap between two steps is at least twice the time the last picture took (frame_us). Fast machines
 * keep the 12 steps a second. */
static long frame_us;                                 /* time of the last render_frame (drawing and sending) */
static unsigned long tile_last_ms;                    /* when the tiles last stepped (ms, from gettimeofday) */
#define MAX_GLIDE 24
static struct glide { const SimSprite *s; short px, py, cx, cy; } glide[24];
static int n_glide, glide_frac = 256;                 /* 0..256: how far the pictures are between the last and the current step */
static void glide_before(void)                        /* positions before MoveObjects() */
{
    n_glide = 0;
    for (SimSprite *sp = sim->sprite; sp && n_glide < 24; sp = sp->next) { glide[n_glide].s = sp; glide[n_glide].px = sp->x; glide[n_glide].py = sp->y; n_glide++; }
}
static void glide_after(void)                         /* and after it */
{
    for (int i = 0; i < n_glide; i++) { glide[i].cx = glide[i].s->x; glide[i].cy = glide[i].s->y; }
}
static void glide_pos(const SimSprite *s, int *x, int *y)
{
    *x = s->x; *y = s->y;
    for (int i = 0; i < n_glide; i++) {
        const struct glide *g = &glide[i];
        int dx, dy;
        if (g->s != s) continue;
        if (g->cx != s->x || g->cy != s->y) return;   /* moved since (should not happen) */
        dx = g->cx - g->px; dy = g->cy - g->py;
        if (dx > MAX_GLIDE || dx < -MAX_GLIDE || dy > MAX_GLIDE || dy < -MAX_GLIDE) return;
        *x = g->px + ((dx * glide_frac) >> 8); *y = g->py + ((dy * glide_frac) >> 8);
        return;
    }
}

static int sprite_rect(const SimSprite *s, struct rect *r, const UBYTE **px, int *w, int *h)
{
    int sx, sy, ox, oy;
    const UBYTE *p = sprite_frame(s, w, h, &ox, &oy);
    if (!p) return 0;
    glide_pos(s, &sx, &sy);
    r->x0 = sx - (view_x << 4) + s->x_offset + ox + TB_W;
    r->y0 = sy - (view_y << 4) + s->y_offset + oy + BAR_H;
    r->x1 = r->x0 + *w - 1;
    r->y1 = r->y0 + *h - 1;
    if (px) *px = p;
    return 1;
}

static void draw_sprite(const struct rect *r, const UBYTE *px, int w, int h)
{
    for (int y = 0; y < h; y++) {
        int dy = r->y0 + y;
        if (dy < BAR_H || dy >= SCR_H) continue;
        for (int x = 0; x < w; x++) {
            int dx = r->x0 + x;
            UBYTE c = px[y * w + x];
            if (c && dx >= TB_W && dx < SCR_W) fb[dy * SCR_W + dx] = c;
        }
    }
}

static void hline(int x0, int x1, int y, UBYTE c)
{
    if (y < BAR_H || y >= SCR_H) return;
    for (int x = x0; x <= x1; x++) if (x >= TB_W && x < SCR_W) fb[y * SCR_W + x] = c;
}

static void vline(int x, int y0, int y1, UBYTE c)
{
    if (x < TB_W || x >= SCR_W) return;
    for (int y = y0; y <= y1; y++) if (y >= BAR_H && y < SCR_H) fb[y * SCR_W + x] = c;
}

/* area the current tool would build on, at the mouse position */
static int cursor_rect(struct rect *r)
{
    int st = editor.tool_state, size = toolSize[st];
    if (hover_x < 0 || size <= 0) return 0;
    r->x0 = TB_W + (hover_x - toolOffset[st] - view_x) * 16;
    r->y0 = BAR_H + (hover_y - toolOffset[st] - view_y) * 16;
    r->x1 = r->x0 + size * 16 - 1;
    r->y1 = r->y0 + size * 16 - 1;
    return 1;
}

static void draw_cursor(const struct rect *r)
{
    hline(r->x0, r->x1, r->y0, PEN_TEXT); hline(r->x0, r->x1, r->y1, PEN_TEXT);
    vline(r->x0, r->y0, r->y1, PEN_TEXT); vline(r->x1, r->y0, r->y1, PEN_TEXT);
}

/* the tool icons of a graphics set (Options > Graphics set > Tool icons of the set): 14 pictures of 33 x 30 (tileset.c) in
 * the order bulldozer, road, rail, power line, park, residential, commercial, industrial, fire, police, power plant,
 * stadium, airport, seaport, 14 the nuclear plant (made from its tiles) and 15..17 query, chalk and eraser (our symbols
 * in the set's frame, colours and landscape, made when the set is loaded); here which one each tool of Micropolis takes
 * (a missing one keeps the Micropolis icon). They are drawn in the grid of the uniform icons. */
static const signed char tool_seticon[NTOOLS] = { 5, 6, 7, 8, 15, 9, 3, 0, 2, 1, 16, 17, 11, 4, 13, 10, 14, 12 };
static const UBYTE *set_icon(int tool, int *w, int *h)
{
    if (!set_icons || !set_objects || tool < 0 || tool >= NTOOLS || tool_seticon[tool] < 0) return NULL;
    return obj_find(set_objects, TS_ICONS, tool_seticon[tool], w, h);
}
static int classic_layout(void) { int w, h; return !toolicons2 || (classic_icons && !set_icon(dozeState, &w, &h)); }
static int tool_x(int i)  { return classic_layout() ? tooldef[i].x : 8 + (i % 3) * 40; }
static int tool_y(int i)  { return classic_layout() ? tooldef[i].y - TB_UP : 58 - TB_UP + (i / 3) * 38; }
static int tool_w(int i)  { return classic_layout() ? (toolicons ? toolicons[2 + i * 10] : 34) : toolicons2_t; }
static int tool_h(int i)  { return classic_layout() ? (toolicons ? toolicons[2 + i * 10 + 1] : 34) : toolicons2_t; }

static int tool_hover = -1;            /* tool icon under the mouse (100 + n: one of the small buttons): its name and cost show in the label (a fixed-place tooltip) */

/* seven small buttons (#49; the turtle since 0.8.20): undo and redo in the status bar, left of the time; the five speeds below
 * the demand display, spread over the width of the icon frames (x 6..121) */
#define NBTN 7
#define BTN_H 20                          /* the speed buttons: 22 x 20 */
#define SPD_W 22
#define SPD_X(k) (6 + ((k) * 47 + 1) / 2)  /* k = 0..4: 23.5 pixels apart */
#define SB_Y0 1                           /* status bar: fields and buttons from row 1 to 19, text on row 13; row 20 black over the map */
#define SB_Y1 (BAR_H - 2)
#define SB_BASE 13
#define SB_BTN_W 21                       /* undo / redo: 21 x 16, rows 2..17 (they do not reach the bar's edges), the arrow in the middle */
#define SB_BTN_H 16
#define SB_CLK_X0 (SCR_W - 51)            /* the time: the field at the right end */
#define SB_UNDO_X (SB_CLK_X0 - 5 - 2 * SB_BTN_W - 1)
static int dem_y(void);
static int btn_y(void);
static int btn_rect(int i, int *x, int *y, int *w, int *h)   /* button i (0..6): where it is; 0 if it is not shown */
{
    if (i < 2) { *x = SB_UNDO_X + i * (SB_BTN_W + 1); *y = SB_Y0 + (SB_Y1 - SB_Y0 + 1 - SB_BTN_H) / 2; *w = SB_BTN_W; *h = SB_BTN_H; return 1; }
    *x = SPD_X(i - 2); *y = btn_y(); *w = SPD_W; *h = BTN_H;
    return *y + BTN_H <= SCR_H;
}
static int btn_at(int mx, int my)
{
    for (int i = 0; i < NBTN; i++) {
        int x, y, w, h;
        if (btn_rect(i, &x, &y, &w, &h) && mx >= x && mx < x + w && my >= y && my < y + h) return 100 + i;
    }
    return -1;
}

static int tool_at(int mx, int my)
{
    { int b = btn_at(mx, my); if (b >= 0) return b; }
    if (mx >= TB_W || my < BAR_H) return -1;
    for (int i = 0; i < NTOOLS; i++) {
        if (mx >= tool_x(i) && mx < tool_x(i) + tool_w(i) && my >= BAR_H + tool_y(i) && my < BAR_H + tool_y(i) + tool_h(i)) return i;
    }
    return -1;
}

struct Device *mp_timer_base;                      /* timer.device for ReadEClock() (the simulation clock) */
static int turtle;                                 /* speed "turtle": the core runs at its slow speed (1), the clock here is 5x slower */
static int speed_level(void) { return SimSpeed == 0 ? 0 : SimSpeed == 1 ? (turtle ? 1 : 2) : SimSpeed + 1; }
static void set_level(int l) { turtle = l == 1; setSpeed(l == 0 ? 0 : l == 1 ? 1 : l - 1); }
/* the speed in a city file: SimSpeed (MiscHis[57], as in the original) and, in a free place behind the original's
 * values, our mark for the turtle (it is "slow" with a brake of ours). Other versions ignore the mark. */
#define TURTLE_SLOT 64
#define TURTLE_MARK 0x5455                                /* "TU" */
static void speed_to_file(void) { MiscHis[TURTLE_SLOT] = (SimSpeed == 1 && turtle) ? TURTLE_MARK : 0; }
static void speed_from_file(void)                         /* after loading a city file: its speed; paused or unknown: medium */
{
    int t = SimSpeed == 1 && (unsigned short)MiscHis[TURTLE_SLOT] == TURTLE_MARK;
    set_level(SimSpeed < 1 || SimSpeed > 3 ? 3 : t ? 1 : SimSpeed + 1);
}

static void bpx(int x, int y, UBYTE pen) { if (x >= 0 && x < SCR_W && y >= 0 && y < SCR_H) fb[y * SCR_W + x] = pen; }

/* the symbols are drawn pixel by pixel into the frame buffer (every screen depth): kind 0 undo, 1 redo, 2 pause, 3..5 play x1..x3, 6 turtle */
static void btn_glyph(int kind, int x, int y, UBYTE pen)
{
    if (kind < 2) {                                      /* hooked arrow with a pointed head: undo points left, redo right (drawn for undo, mirrored for redo) */
        #define UPX(cx, cy) bpx(kind == 0 ? x + (cx) : x + 17 - (cx), y + (cy), pen)
        for (int c = 0; c < 4; c++)                       /* the head: the tip at column 2, it widens by one row up and down per column */
            for (int r = 4 - c; r <= 5 + c; r++) UPX(2 + c, r);
        for (int c = 5; c <= 16; c++) { UPX(c, 4); UPX(c, 5); }   /* the shaft, two pixels thick, centred on the head */
        for (int r = 6; r <= 11; r++) { UPX(15, r); UPX(16, r); } /* the tail going down at the far end */
        #undef UPX
    } else if (kind == 6) {                              /* a turtle walking right */
        static const char *const tt[7] = { "    #####      ", "  #########    ", " ########### ##", " ##############",
                                           "############   ", "  ##     ##    ", "  ##     ##    " };
        for (int r = 0; r < 7; r++) for (int c = 0; c < 15; c++) if (tt[r][c] == '#') bpx(x + 1 + c, y + 2 + r, pen);
    } else if (kind == 2) {                              /* two bars */
        for (int r = 0; r < 10; r++) for (int k = 0; k < 3; k++) { bpx(x + 4 + k, y + 1 + r, pen); bpx(x + 11 + k, y + 1 + r, pen); }
    } else {                                              /* one to three triangles pointing right */
        int n = kind - 2, start = x + (18 - (4 + (n - 1) * 5)) / 2;
        for (int t = 0; t < n; t++)
            for (int c = 0; c < 4; c++)
                for (int r = 0; r < 5 - c; r++) {         /* the half height shrinks towards the tip */
                    bpx(start + t * 5 + c, y + 5 - r, pen);
                    bpx(start + t * 5 + c, y + 5 + r, pen);
                }
    }
}

/* The tool palette in the grey 3D look of the Workbench (as the GadTools windows and the menus): grey panel, raised buttons
 * (light top and left, dark bottom and right), the chosen tool and speed pressed in; what only shows something (name and
 * cost, the demand) sits in a dark field set into the panel. Pens: PEN_GREY, PEN_TEXT (white), 0 (black), PEN_BAR (dark);
 * on 16 colour screens these are the fixed colours 1, 2, 0 and 3, so the look needs no colour of the tiles. */
#define TB_BLACK 0
static void tb_fill(int x0, int y0, int x1, int y1, UBYTE c)
{
    if (y1 >= SCR_H) y1 = SCR_H - 1;
    for (int y = y0; y <= y1; y++) memset(fb + y * SCR_W + x0, c, (size_t)(x1 - x0 + 1));
}
static void tb_bevel(int x0, int y0, int x1, int y1, int up)       /* a 1 pixel frame: up = raised, else pressed in */
{
    UBYTE a = up ? PEN_TEXT : TB_BLACK, b = up ? TB_BLACK : PEN_TEXT;
    for (int x = x0; x <= x1; x++) { bpx(x, y0, a); bpx(x, y1, b); }
    for (int y = y0; y <= y1; y++) { bpx(x0, y, a); bpx(x1, y, b); }
    bpx(x1, y0, PEN_GREY); bpx(x0, y1, PEN_GREY);                    /* corners grey, as the Workbench's gadgets */
}
#define TB_LABEL_X0 3                     /* the dark field of name and cost: 17 characters from x 5 */
#define TB_LABEL_X1 141
#define TB_GRID_X0 6                      /* outer edges of the frames of the uniform icons: the demand field lines up with them */
#define TB_GRID_X1 121

static void draw_tool_buttons(void)               /* the five speed buttons in the palette (undo and redo: see draw_status) */
{
    for (int i = 2; i < NBTN; i++) {
        int x, y, w, h, on = speed_level() == i - 2;                 /* the chosen speed: pressed in, its symbol one pixel down and right */
        if (!btn_rect(i, &x, &y, &w, &h)) return;
        tb_fill(x, y, x + w - 1, y + h - 1, PEN_GREY);
        btn_glyph(i == 2 ? 2 : i == 3 ? 6 : i - 1, x + 3 + on, y + 4 + on, TB_BLACK);   /* the symbols are drawn for 18 pixels: centred in 22 */
        tb_bevel(x, y, x + w - 1, y + h - 1, !on);
    }
}

/* the status bar (#49): the name of the city, the last message, undo and redo, the time of day, each in its own field or
 * button on the grey bar (date, funds, population and speed are in the screen title bar above). Drawn when its text changes. */
static void draw_status(const char *name, const char *msg, const char *clk)
{
    int mx0 = TB_W - 1, mx1 = SB_UNDO_X - 5, n = (mx1 - mx0 - 6) / 8;   /* the message field: its dark left edge right above the dark line left of the map */
    char line[200];
    tb_fill(0, 0, SCR_W - 1, BAR_H - 1, PEN_GREY);
    gfx_colors(PEN_TEXT, PEN_BAR);
    tb_fill(TB_LABEL_X0, SB_Y0, TB_LABEL_X1, SB_Y1, PEN_BAR);           /* the name: as wide as the field of name and cost below it */
    snprintf(line, sizeof line, "%.16s", name); gfx_print(6, SB_BASE, line);
    tb_bevel(TB_LABEL_X0, SB_Y0, TB_LABEL_X1, SB_Y1, 0);
    if (mx1 > 160) {                                                   /* the message */
        tb_fill(mx0, SB_Y0, mx1, SB_Y1, PEN_BAR);
        if (n > 199) n = 199;
        snprintf(line, sizeof line, "%.*s", n, msg); gfx_print(mx0 + 4, SB_BASE, line);
        tb_bevel(mx0, SB_Y0, mx1, SB_Y1, 0);
    }
    for (int i = 0; i < 2; i++) {                                      /* undo, redo: the arrow (columns 2..16, rows 1..11 of its box) in the middle */
        int x, y, w, h;
        btn_rect(i, &x, &y, &w, &h);
        btn_glyph(i, x + (w - 15) / 2 - 2, y + (h - 11) / 2 - 1, TB_BLACK);
        tb_bevel(x, y, x + w - 1, y + h - 1, 1);
    }
    tb_fill(SB_CLK_X0, SB_Y0, SCR_W - 4, SB_Y1, PEN_BAR);              /* the time */
    gfx_print(SB_CLK_X0 + 4, SB_BASE, clk);
    tb_bevel(SB_CLK_X0, SB_Y0, SCR_W - 4, SB_Y1, 0);
    memset(fb + (BAR_H - 1) * SCR_W + TB_W - 1, TB_BLACK, (size_t)(SCR_W - TB_W + 1));
    memset(fb + (BAR_H - 1) * SCR_W + TB_LABEL_X0, TB_BLACK, (size_t)(TB_LABEL_X1 - TB_LABEL_X0)); fb[(BAR_H - 1) * SCR_W + TB_LABEL_X1] = PEN_GREY;   /* the top edge of the palette's name field (see draw_toolbar) */   /* a dark line above the map, as the one left of it (right and at the bottom the screen's edge ends it: a light edge there would cost scroll time) */
}

static void draw_toolbar(void)
{
    char line[40];
    if (!tb_label_only) {                                        /* (the mouse only moved to another icon: just the label above the icons, name and price) */
    tb_fill(0, BAR_H, TB_W - 2, SCR_H - 1, PEN_GREY);
    for (int y = BAR_H; y < SCR_H; y++) fb[y * SCR_W + TB_W - 1] = TB_BLACK;   /* a dark line between the panel and the map */
    if (!classic_layout()) {
        const UBYTE *px0 = toolicons2 + 4 + toolicons2_n * 3;
        int t = toolicons2_t;
        for (int i = 0; i < NTOOLS; i++) {
            const UBYTE *px = px0 + (long)(i * 2 + (i == editor.tool_state ? 1 : 0)) * t * t;
            int sw, sh;
            const UBYTE *sp = set_icon(i, &sw, &sh);
            int on = i == editor.tool_state, fx = tool_x(i), fy = BAR_H + tool_y(i);
            if (sp) {                                            /* the set's icon, centred in the cell; chosen: pressed in */
                int x0 = tool_x(i) + (t - sw) / 2 + on, y0 = BAR_H + tool_y(i) + (t - sh) / 2 + on;
                for (int y = 0; y < sh && y0 + y < SCR_H; y++)
                    for (int x = 0; x < sw; x++) {
                        UBYTE c = sp[y * sw + x];
                        if (on && (x < 2 || y < 2 || x >= sw - 2 || y >= sh - 2) && c >= TS_PEN0) c = (UBYTE)(TS_PEN0 + ((c - TS_PEN0) | 32));   /* its edge at half brightness: sunken */
                        fb[(y0 + y) * SCR_W + x0 + x] = c;
                    }
            } else
            for (int y = 0; y < t - on; y++) {                   /* chosen: one pixel down and right, as a pressed button */
                int dy = fy + on + y;
                if (dy >= SCR_H) break;
                memcpy(fb + dy * SCR_W + fx + on, px + y * t, t - on);
            }
            tb_bevel(fx - 2, fy - 2, fx + t + 1, fy + t + 1, !on);
        }
    } else if (toolicons) {
        const UBYTE *tab = toolicons + 2;
        for (int i = 0; i < NTOOLS; i++) {
            int w = tab[i * 10], h = tab[i * 10 + 1];
            const UBYTE *px = toolicons + *(const ULONG *)(tab + i * 10 + (i == editor.tool_state ? 6 : 2));
            for (int y = 0; y < h; y++) {
                int dy = BAR_H + tooldef[i].y - TB_UP + y;
                if (dy >= SCR_H) break;
                for (int x = 0; x < w; x++) fb[dy * SCR_W + tooldef[i].x + x] = px[y * w + x] ? px[y * w + x] : PEN_GREY;
            }
        }
    }
    draw_tool_buttons();
    }
    tb_fill(TB_LABEL_X0, BAR_H, TB_LABEL_X1, BAR_H + TB_LABEL_H - 1, PEN_BAR);
    if (tool_hover >= 100) {                                           /* a small button: its name */
        static const char *const bname[NBTN] = { N_("Undo"), N_("Redo"), N_("Pause"), N_("Turtle"), N_("Slow"), N_("Medium"), N_("Fast") };   /* the order of the buttons */
        if (tool_hover - 100 < NBTN) {
            gfx_target(fb, SCR_W);
            gfx_colors(PEN_V_YELLOW, PEN_BAR);
            sprintf(line, "%-17.17s", T(bname[tool_hover - 100]));
            gfx_print(5, BAR_H + 14, line);
        }
    } else {   int t = tool_hover >= 0 ? tool_hover : editor.tool_state;              /* name and cost of the tool under the mouse, else of the chosen one */
        if (t >= 0 && t < NTOOLS) {
            gfx_target(fb, SCR_W);
            gfx_colors(tool_hover >= 0 ? PEN_V_YELLOW : PEN_TEXT, PEN_BAR);
            sprintf(line, "%-17.17s", T(tooldef[t].name));
            gfx_print(5, BAR_H + 14, line);
            if (tooldef[t].cost) { sprintf(line, T("Cost: $%d"), tooldef[t].cost); gfx_print(5, BAR_H + 30, line); }
        }
    }
    tb_bevel(TB_LABEL_X0, BAR_H - 1, TB_LABEL_X1, BAR_H + TB_LABEL_H - 1, 0);   /* its dark top edge on the row of the dark line above the map: right under the status bar's fields, as over the map */
}

/* chalk notes: world pixel polylines. Cells they touch (now or in the last frame) are redrawn every frame, then the lines go on top. */
static UBYTE ink_cur[WORLD_Y][WORLD_X], ink_prev[WORLD_Y][WORLD_X];
static int ink_prev_any;

static void ink_mark(int wx, int wy)
{
    int cx = wx >> 4, cy = wy >> 4;
    if (cx >= 0 && cx < WORLD_X && cy >= 0 && cy < WORLD_Y) ink_cur[cy][cx] = 1;
}

static void ink_pixel(int wx, int wy, UBYTE pen)
{
    int x = TB_W + wx - (view_x << 4), y = BAR_H + wy - (view_y << 4);
    if (x >= TB_W && x < SCR_W && y >= BAR_H && y < SCR_H) fb[y * SCR_W + x] = pen;
}

static void ink_line(int x0, int y0, int x1, int y1, UBYTE pen)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        ink_pixel(x0, y0, pen); ink_pixel(x0 + 1, y0, pen);
        if (x0 == x1 && y0 == y1) break;
        { int e2 = 2 * err; if (e2 >= dy) { err += dy; x0 += sx; } if (e2 <= dx) { err += dx; y0 += sy; } }
    }
}

static void ink_walk(int draw)            /* draw = 0: mark the touched cells, 1: draw the lines */
{
    for (Ink *ink = sim->overlay; ink; ink = ink->next) {
        int x = ink->points[0].x, y = ink->points[0].y;
        UBYTE pen = ink->color == COLOR_WHITE ? PEN_TEXT : PEN_V_YELLOW;
        if (!draw) ink_mark(x, y); else ink_pixel(x, y, pen);
        for (int i = 1; i < ink->length; i++) {
            int nx = x + ink->points[i].x, ny = y + ink->points[i].y;
            if (draw) ink_line(x, y, nx, ny, pen);
            else {
                int n = (abs(nx - x) > abs(ny - y) ? abs(nx - x) : abs(ny - y)) / 8 + 1;
                for (int k = 0; k <= n; k++) ink_mark(x + (nx - x) * k / n, y + (ny - y) * k / n);
            }
            x = nx; y = ny;
        }
    }
}

static void ink_prepare(void)             /* before the tiles are drawn: which cells must be redrawn */
{
    int any = 0;
    memset(ink_cur, 0, sizeof ink_cur);
    if (sim->overlay) { ink_walk(0); any = 1; }
    if (any || ink_prev_any) {
        for (int row = 0; row < VIEW_ROWS; row++)
            for (int col = 0; col < VIEW_COLS; col++) {
                int mx = view_x + col, my = view_y + row;
                if (mx < WORLD_X && my < WORLD_Y && (ink_cur[my][mx] || ink_prev[my][mx])) { redraw[row][col] = 1; if (ink_cur[my][mx]) deco[row][col] = 1; }
            }
    }
    memcpy(ink_prev, ink_cur, sizeof ink_prev);
    ink_prev_any = any;
}

/* mark every cell touched by a pixel rectangle; on_top: something is drawn there now (a sprite, the cursor), not just cleared away */
static void mark_rect(const struct rect *r, int on_top)
{
    int c0 = (r->x0 - TB_W) >> 4, c1 = (r->x1 - TB_W) >> 4;
    int r0 = (r->y0 - BAR_H) >> 4, r1 = (r->y1 - BAR_H) >> 4;
    if (r->x0 < TB_W) c0 = 0;
    if (r->y0 < BAR_H) r0 = 0;
    if (c0 < 0) c0 = 0;
    if (r0 < 0) r0 = 0;
    if (c1 >= VIEW_COLS) c1 = VIEW_COLS - 1;
    if (r1 >= VIEW_ROWS) r1 = VIEW_ROWS - 1;
    for (int y = r0; y <= r1; y++)
        for (int x = c0; x <= c1; x++) { redraw[y][x] = 1; if (on_top) deco[y][x] = 1; }
}

/* ---------- panel windows ----------
 * Message, budget, evaluation, history graphs, query box and the overview map are ordinary Intuition windows on the
 * game screen: title bar, drag bar, depth and close gadget; the user can move them (they cannot be resized). The
 * modules (budget_ui.c, eval_ui.c, ...) draw their content into the scratch buffer at their own coordinates; this file
 * blits that area into the window. A panel is open exactly while its *visible flag is set: modules and commands set
 * and clear the flags, sync_panels() opens, redraws and closes the windows accordingly. */
static UBYTE *scratch;                      /* MAX_W x MAX_H chunky buffer the panel modules draw into */
#define SCRATCH_STRIDE MAX_W

struct panel {
    const char *title;
    int *visible, *dirty;
    int ox, oy, w, h;                        /* content area in scratch coordinates (= the module's coordinates) */
    void (*draw)(void);                      /* draws the content into scratch */
    int (*click)(int x, int y);              /* left click, in scratch coordinates; may be NULL */
    void (*close)(void);                     /* close gadget / Esc: closes the panel (budget: Continue) */
    int placement;                           /* 0 centre, 1 top right, 2 bottom right */
    int wants_move;                          /* also wants IDCMP_MOUSEMOVE (the map drags) */
    struct Window *win;
};
enum { P_NOTICE, P_BUDGET, P_EVAL, P_GRAPH, P_QUERY, P_MAP, NPANELS };
#define MAPWIN_W (MV_W + 2)
#define MAPWIN_H (MV_H + 2)
static int map_panel_dirty = 1, map_view_x = -1, map_view_y = -1;

static void draw_map(void)    { map_blit(scratch, SCRATCH_STRIDE, 1, 1, view_x, view_y, VIEW_COLS, VIEW_ROWS); pl_bevel(scratch, SCRATCH_STRIDE, 0, 0, MAPWIN_W, MAPWIN_H, 0); }   /* the map in a sunken frame */
static void close_query(void) { query_visible = 0; }
static void close_notice(void) { notice_close(); }
static void close_map(void) { map_visible = 0; }
static struct panel panels[NPANELS] = {
    { N_("Message"),             &notice_visible, &notice_dirty, 0, 0, 440, 200, NULL, notice_click, close_notice, 0, 0, NULL },   /* size from notice_size, drawn by notice_render (screen font) */
    { N_("Budget"),              &budget_none,    &budget_dirty, 0, 0, 0, 0, NULL, NULL, NULL, 0, 0, NULL },   /* never shown: the budget is a GadTools window (budget_window); the slot keeps the WINn numbers of the prefs */
    { "City Evaluation",     &eval_visible,   &eval_dirty,   0, 0, 400, 300, NULL, eval_click, eval_close, 0, 0, NULL },   /* size from eval_size, drawn by eval_render (screen font) */
    { N_("History"),             &graph_visible,  &graph_dirty,  0, 0, 400, 300, NULL, graph_click, graph_close, 0, 0, NULL },   /* size from graph_size, drawn by graph_render (screen font, GadTools) */
    { N_("Query"),               &query_visible,  &query_dirty,  0, 0, 300, 120, NULL, NULL, close_query, 1, 0, NULL },   /* size from query_size, drawn by query_render (screen font) */
    { N_("Overview map"),        &map_visible,    &map_panel_dirty, 0, 0, MAPWIN_W, MAPWIN_H, draw_map, NULL, close_map, 2, 1, NULL },
};

static void open_info_panel(int which)       /* menu / key: show or hide a window */
{
    *panels[which].visible = !*panels[which].visible;
    if (*panels[which].visible) *panels[which].dirty = 1;
}

static int panels_open(void)
{
    int n = 0;
    for (int i = 0; i < NPANELS; i++) n += panels[i].win != NULL;
    return n;
}

/* How the picture reaches the screen (BLIT= tooltype; on chipset screens only auto, atlas and wpa = WriteChunkyPixels):
 * auto   the default: measures atlas, wpa and wpa merged (one rectangle a frame, AUTO_MERGE) for a few seconds after the start
 *        and keeps the fastest (see auto_step)
 * atlas  the tile set is kept in the graphics card's memory, a cell that shows only its tile is copied there by the card
 *        (BltBitMapRastPort), everything else goes the wpa way. Wins where the bus is slow and the CPU fast: on a ZZ9000 in a
 *        Zorro II slot (68060, 8 bit) a frame goes out in 8-10 ms instead of 13-15 ms. Loses on a slow CPU, where every blit
 *        costs ~0.5 ms in graphics.library and the driver: A3000 68030 (FS-UAE, real speed, Picasso IV) 36-69 ms against 15-18 ms.
 *        If the bitmap cannot be made, wpa is used.
 * wpa    WritePixelArray (cybergraphics)
 * p96    p96WritePixelArray (Picasso96API.library), 8 bit screens
 * chunky WriteChunkyPixels (graphics.library), 8 bit screens
 * Deeper screens always go through WriteLUTPixelArray (the frame buffer holds palette indices). */
enum { BM_WPA, BM_P96, BM_CHUNKY, BM_ATLAS, BM_AUTO };
static const char *const blit_name[] = { "wpa", "p96", "chunky", "atlas", "auto" };
static int blit_mode = BM_AUTO;
/* BLIT=auto: phase 0 sends with the atlas, phase 1 without it; each phase lasts until AUTO_FRAMES frames with together at least
 * AUTO_CELLS changed cells were sent (frames with more than AUTO_MAX_CELLS, full redraws, do not count). The time per changed
 * cell decides; the atlas is freed when wpa wins. */
#define AUTO_FRAMES 100
#define AUTO_CELLS 3000
#define AUTO_MAX_CELLS 600                  /* frames with more changed cells (scrolling, a full redraw) do not count; animated tiles alone can be 250 */
static int auto_phase;
static long auto_us[5], auto_cells[5], auto_frames[5];      /* per phase, see auto_kinds() */
/* MERGE= tooltype: changed cells are sent as rectangles; a rectangle may include this many unchanged cells (16x16) to save a
 * blit. -1 = one blit per run of changed cells in a row, as up to 0.8.14. Measured on a ZZ9000 in a Zorro II slot (68060):
 * a blit costs about 70 us, a pixel about 0.55 us (the bus), so one unchanged cell costs twice what a saved blit brings:
 * 0 = only rectangles without unchanged cells (runs of the same columns one below the other). */
static int merge_waste = 0;
static int merge_given;                    /* MERGE= given: BLIT=auto leaves its value alone */
/* BLIT=auto on RTG also measures wpa with this merge_waste: all changed cells of a frame go as one rectangle with the
 * unchanged ones between them. Wins where a call costs much and a pixel little: IndiECS on an A500 (68030/40, 768x576,
 * 8 bit): a call about 700 us, a pixel 65-73 ns; 157 us per changed cell against 500-765 us with MERGE=0 (Thomas's logs,
 * 2026-12-13). Loses where the bus is slow (ZZ9000 in Zorro II: a pixel 0.55 us), and auto then does not take it. */
#define AUTO_MERGE 40                      /* taken only at half the time per cell or less: it costs a frame buffer copy on every scroll step */
#define ATLAS_TALL 64                      /* the atlas: 15 columns of 64 tiles (16 x 1024 pixels each, the layout of tiles.bin) */
static struct BitMap *atlas;
static int true_color;                     /* screen deeper than 8 bit: blit through a colour table */
static int planar;                         /* chipset screen (OCS/ECS/AGA): bitplanes, chunky data goes through WriteChunkyPixels */
static int planar16;                       /* ... with only 16 colours (OCS/ECS hires): every pixel goes through lut16 first */
static UBYTE lut16[256];                   /* palette index -> one of the 16 screen colours */
static UBYTE pal16[16 * 3];                /* the 16 screen colours */

/* 16 colour palette from the game's 256: slots 0..3 are the system pens (black, grey, white, the dark blue of the panels), the other
 * twelve are chosen by how much of the tile art each colour covers (farthest point first, then a few k-means rounds). */
static int set_ecs;                        /* the graphics set in use is an ECS version (16 colours: taken as they are) */
static void build_pal16(void)
{
    static const UBYTE fixed[4][3] = { {0x00,0x00,0x00}, {0xaa,0xaa,0xaa}, {0xff,0xff,0xff}, {0x20,0x28,0x50} };
    long hist[256], w[256];
    int cn = 4;
    long cen[16][3];
    memset(hist, 0, sizeof hist);
    if (tiles) for (long i = 0; i < 960L * 256; i++) hist[tiles[i]]++;
    for (int i = 0; i < 256; i++) w[i] = hist[i] + (i >= 32 ? 400 : 0);       /* the user interface colours count, too */
    for (int i = PEN_DEM_HI; i < PEN_DEM_LO + 3; i++) w[i] = 0;             /* except the bar edges: they take the nearest colour */
    for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) cen[i][k] = fixed[i][k];
    if (tileset_on && set_ecs) {                           /* a set painted for ECS: its 16 colours as they are */
        for (int c = 0; c < 16; c++) for (int k = 0; k < 3; k++) cen[c][k] = palette[(TS_PEN0 + c) * 3 + k];
        cn = 16;
    }
    #define D2(i, c) ((long)(palette[(i)*3]-cen[c][0])*(palette[(i)*3]-cen[c][0])*2 + (long)(palette[(i)*3+1]-cen[c][1])*(palette[(i)*3+1]-cen[c][1])*4 + (long)(palette[(i)*3+2]-cen[c][2])*(palette[(i)*3+2]-cen[c][2])*3)
    while (cn < 16) {                                      /* the colour that is worst represented (weighted) becomes a new centre */
        long best = -1; int bi = 0;
        for (int i = 0; i < 256; i++) {
            long d = -1;
            for (int c = 0; c < cn; c++) { long e = D2(i, c); if (d < 0 || e < d) d = e; }
            d = (d >> 4) * (w[i] > 0 ? (w[i] > 20000 ? 20000 : w[i]) : 0);
            if (d > best) { best = d; bi = i; }
        }
        for (int k = 0; k < 3; k++) cen[cn][k] = palette[bi * 3 + k];
        cn++;
    }
    for (int it = 0; it < 6 && !(tileset_on && set_ecs); it++) {   /* the twelve free centres move to the weighted mean of their colours */
        long sum[16][3], cnt[16];
        memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt);
        for (int i = 0; i < 256; i++) {
            long d = -1; int bc = 0;
            for (int c = 0; c < 16; c++) { long e = D2(i, c); if (d < 0 || e < d) { d = e; bc = c; } }
            sum[bc][0] += palette[i * 3] * w[i]; sum[bc][1] += palette[i * 3 + 1] * w[i]; sum[bc][2] += palette[i * 3 + 2] * w[i]; cnt[bc] += w[i];
        }
        for (int c = 4; c < 16; c++) if (cnt[c]) for (int k = 0; k < 3; k++) cen[c][k] = sum[c][k] / cnt[c];
    }
    for (int i = 0; i < 256; i++) {
        long d = -1; int bc = 0;
        for (int c = 0; c < 16; c++) { long e = D2(i, c); if (d < 0 || e < d) { d = e; bc = c; } }
        lut16[i] = (UBYTE)bc;
    }
    lut16[0] = 0;
    if (tileset_on && set_ecs) for (int c = 0; c < 16; c++) lut16[TS_PEN0 + c] = (UBYTE)c;   /* also where two colours are equal */
    for (int c = 0; c < 16; c++) for (int k = 0; k < 3; k++) pal16[c * 3 + k] = (UBYTE)cen[c][k];
    #undef D2
}
static ULONG ctable[256];                  /* 0x00RRGGBB for each palette index */

/* Chipset screens: our own chunky-to-planar conversion (c2p.h), about 2.7 times faster than WriteChunkyPixels on a 68030
 * (AGA, 8 planes). It writes straight into the screen's bitmap, so it goes through the window's layer by hand: only the visible
 * parts (ClipRects that are not obscured) are written, as graphics.library would do; a part that does not start and end on a 16 pixel
 * column (a panel window over the map) goes the WriteChunkyPixels way. Returns 0 when it cannot be used at all. */
static int own_c2p = 1;                    /* BLIT=wcp: chipset screens use only WriteChunkyPixels (as up to 0.8.20) */
static int c2p_layer(UBYTE *buf, int stride, int sx, int sy, struct RastPort *rp, int dx, int dy, int w, int h)
{
    struct Layer *ly = rp->Layer;
    struct BitMap *bm = rp->BitMap;
    int depth = GetBitMapAttr(bm, BMA_DEPTH);
    if (!own_c2p || !ly || (depth != 8 && depth != 4) || w <= 0 || h <= 0) return 0;
    if (ly->Scroll_X || ly->Scroll_Y || ly->SuperBitMap) return 0;
    {
        int x0 = ly->bounds.MinX + dx, y0 = ly->bounds.MinY + dy, x1 = x0 + w - 1, y1 = y0 + h - 1;   /* screen coordinates */
        const UBYTE *lut = planar16 ? lut16 : NULL;
        LockLayerRom(ly);
        WaitBlit();                                                       /* a scroll or tile blit may still be at work */
        for (struct ClipRect *cr = ly->ClipRect; cr; cr = cr->Next) {
            int ax, ay, bx, by;
            if (cr->obscured) continue;                                     /* covered by another window (simple refresh: nothing to keep) */
            ax = cr->bounds.MinX > x0 ? cr->bounds.MinX : x0; bx = cr->bounds.MaxX < x1 ? cr->bounds.MaxX : x1;
            ay = cr->bounds.MinY > y0 ? cr->bounds.MinY : y0; by = cr->bounds.MaxY < y1 ? cr->bounds.MaxY : y1;
            if (ax > bx || ay > by) continue;
            if ((ax & 15) == 0 && ((bx + 1) & 15) == 0)
                c2p16(bm, depth, buf + (long)(sy + ay - y0) * stride + sx + (ax - x0), stride, ax, ay, bx - ax + 1, by - ay + 1, lut);
            else {                                                        /* not on 16 pixel columns: the system's way, for this part only */
                static UBYTE band[MAX_W * 16];
                for (int yy = ay; yy <= by; yy += 16) {
                    int n = by - yy + 1 < 16 ? by - yy + 1 : 16, ww = bx - ax + 1;
                    const UBYTE *src = buf + (long)(sy + yy - y0) * stride + sx + (ax - x0);
                    if (lut) { UBYTE *d = band; for (int r = 0; r < n; r++) for (int xx = 0; xx < ww; xx++) *d++ = lut[src[r * stride + xx]]; src = band; }
                    WriteChunkyPixels(rp, ax - ly->bounds.MinX, yy - ly->bounds.MinY, bx - ly->bounds.MinX, yy + n - 1 - ly->bounds.MinY,
                                      (UBYTE *)src, lut ? ww : stride);
                }
            }
        }
        UnlockLayerRom(ly);
    }
    return 1;
}

/* copy a rectangle of a chunky buffer into a window's rastport (palette screens: LUT8, deeper screens: colour table) */
static void blit_buf(UBYTE *buf, int stride, int sx, int sy, struct RastPort *rp, int dx, int dy, int w, int h)
{
    if (planar && c2p_layer(buf, stride, sx, sy, rp, dx, dy, w, h)) ;
    else if (planar16) {
        static UBYTE band[MAX_W * 16];
        for (int y0 = 0; y0 < h; y0 += 16) {
            int n = h - y0 < 16 ? h - y0 : 16;
            UBYTE *d = band;
            for (int r = 0; r < n; r++) {
                const UBYTE *src = buf + (sy + y0 + r) * stride + sx;
                for (int x = 0; x < w; x++) *d++ = lut16[src[x]];
            }
            WriteChunkyPixels(rp, dx, dy + y0, dx + w - 1, dy + y0 + n - 1, band, w);
        }
    } else if (planar)
        WriteChunkyPixels(rp, dx, dy, dx + w - 1, dy + h - 1, buf + sy * stride + sx, stride);
    else if (true_color)
        WriteLUTPixelArray(buf + sy * stride + sx, 0, 0, stride, rp, ctable, dx, dy, w, h, CTABFMT_XRGB8);
    else if (blit_mode == BM_P96 && P96Base) {
        struct RenderInfo ri;
        ri.Memory = buf; ri.BytesPerRow = (WORD)stride; ri.pad = 0; ri.RGBFormat = RGBFB_CLUT;
        p96WritePixelArray(&ri, sx, sy, rp, dx, dy, w, h);
    } else if (blit_mode == BM_CHUNKY)
        WriteChunkyPixels(rp, dx, dy, dx + w - 1, dy + h - 1, buf + sy * stride + sx, stride);
    else
        WritePixelArray(buf, sx, sy, stride, rp, dx, dy, w, h, RECTFMT_LUT8);
    stats.bytes += (long)w * h;
}

/* debug log: how much memory the screen's graphics card has free (P96 only). Other screens (Workbench, Directory Opus ...)
 * share it; when it is short P96 keeps the atlas in fast RAM, and the atlas then has no advantage. */
static void card_mem_log(struct Screen *scr, const char *when)
{
    ULONG board, total = 0, free_ = 0, largest = 0;
    STRPTR name = NULL;
    char b[160];
    if (!P96Base || !debug_log) return;
    board = p96GetModeIDAttr(GetVPModeID(&scr->ViewPort), P96IDA_BOARDNUMBER);
    if (board == (ULONG)-1) return;
    if (p96GetBoardDataTags(board, P96BD_BoardName, (ULONG)&name, P96BD_TotalMemory, (ULONG)&total, P96BD_FreeMemory, (ULONG)&free_,
                            P96BD_LargestFreeMemory, (ULONG)&largest, TAG_DONE) < 0) return;
    sprintf(b, "card memory %s: %s, total %lu KB, free %lu KB, largest free block %lu KB", when, name ? (char *)name : "?",
            (unsigned long)(total >> 10), (unsigned long)(free_ >> 10), (unsigned long)(largest >> 10));
    logmsg(b);
}

/* the colours of the screen from palette[] (8 bit: all 256; true colour: the colour table and the system pens; 16 colours: pal16) */
static void screen_palette(struct Screen *scr)
{
    if (true_color) {
        for (int i = 0; i < 256; i++)
            ctable[i] = ((ULONG)palette[i * 3] << 16) | ((ULONG)palette[i * 3 + 1] << 8) | palette[i * 3 + 2];
        {   static const UBYTE sys[4][3] = { {0x00,0x00,0x00}, {0xaa,0xaa,0xaa}, {0xff,0xff,0xff}, {0x40,0x48,0x70} };   /* the system pens of this screen (menus, window borders) */
            ULONG sp[2 + 4 * 3];
            sp[0] = (4UL << 16);
            for (int i = 0; i < 12; i++) sp[1 + i] = (ULONG)sys[i / 3][i % 3] * 0x01010101UL;
            sp[13] = 0;
            LoadRGB32(&scr->ViewPort, sp);
        }
    } else if (planar16) {
        ULONG pal[2 + 16 * 3];
        pal[0] = (16UL << 16);
        for (int i = 0; i < 16 * 3; i++) pal[1 + i] = (ULONG)pal16[i] * 0x01010101UL;
        pal[1 + 16 * 3] = 0;
        LoadRGB32(&scr->ViewPort, pal);
    } else {
        static ULONG pal[2 + 256 * 3];
        pal[0] = (256UL << 16);
        for (int i = 0; i < 256 * 3; i++) pal[1 + i] = (ULONG)palette[i] * 0x01010101UL;
        {   /* entries 17-19 are the mouse pointer's colours (also of the busy clock); the game graphics do not use 16-31.
               Take them from the user's pointer preferences, else the pointer is blue (the game palette has blue there). */
            struct Preferences pr;
            if (GetPrefs(&pr, sizeof pr)) {
                UWORD c[3] = { pr.color17, pr.color18, pr.color19 };
                for (int i = 0; i < 3; i++)
                    for (int k = 0; k < 3; k++) pal[1 + (17 + i) * 3 + k] = (ULONG)(((c[i] >> (8 - 4 * k)) & 15) * 0x11) * 0x01010101UL;
            }
        }
        pal[1 + 256 * 3] = 0;
        LoadRGB32(&scr->ViewPort, pal);
    }
}

static int dbg_atlas_direct;                /* test option atlasdirect: chipset atlas written straight into chip RAM (the old way) */
static char dbg_atlas_dump[120];            /* test option atlasdump=PATH: write the chipset atlas's planes to a file */

/* the chipset atlas through a small buffer in fast RAM: 16 rows (one tile high, all columns) at a time are made there by c2p,
 * then copied into the chip RAM in longs. The CPU waits for every access to chip RAM, often long while a 16 colour HiRes
 * picture is shown; this way it makes half as many (a long instead of a word; on a 32 bit chip bus one access) and none
 * during the c2p work. Only for an interleaved atlas (one block, the rows of all planes one after another). 0 = not done. */
static int atlas_c2p_band(struct BitMap *bm, int depth, int cols)
{
    ULONG bpr = bm->BytesPerRow, band = bpr * 16;
    struct BitMap fb;
    UBYTE *buf;
    for (int p = 1; p < depth; p++)                     /* interleaved: plane p starts p rows' worth of one plane later */
        if ((ULONG)(bm->Planes[p] - bm->Planes[0]) >= bpr) return 0;
    if (((ULONG)bm->Planes[0] & 3) || (band & 3) || !(buf = AllocVec(band, MEMF_ANY))) return 0;
    fb = *bm;
    fb.Rows = 16;
    for (int p = 0; p < depth; p++) fb.Planes[p] = buf + (bm->Planes[p] - bm->Planes[0]);
    for (int r = 0; r < ATLAS_TALL; r++) {             /* tile row r of every column */
        for (int c = 0; c < cols; c++)
            c2p16(&fb, depth, tiles + (long)c * ATLAS_TALL * 256 + (long)r * 256, 16, c * 16, 0, 16, 16, planar16 ? lut16 : NULL);
        CopyMemQuick(buf, bm->Planes[0] + r * band, band);
    }
    FreeVec(buf);
    return 1;
}

/* log where P96 keeps the atlas now (it may move bitmaps between the card and fast RAM, e.g. only once they are used as the
 * source of blits): once after drawing it, once more when BLIT=auto has used it for its measurement */
static struct Screen *g_scr;
static void atlas_where(struct Screen *scr, const char *when)
{
    char b[160];
    if (!atlas || !P96Base || !p96GetBitMapAttr(atlas, P96BMA_ISP96)) return;
    {   struct RenderInfo ri;
        LONG lock = p96LockBitMap(atlas, (UBYTE *)&ri, sizeof ri);
        ULONG onb = p96GetBitMapAttr(atlas, P96BMA_ISONBOARD);
        p96UnlockBitMap(atlas, lock);
        snprintf(b, sizeof b, "atlas %s: P96 bitmap %s", when, onb ? "in the card's memory" : "NOT in the card's memory");
    }
    logmsg(b);
    snprintf(b, sizeof b, "with the atlas %s", when);
    if (scr) card_mem_log(scr, b);
}

/* the tile set as a bitmap in the graphics card's memory (BLIT=atlas); 0 = not possible, the wpa way is used */
static int atlas_make(struct Screen *scr)
{
    struct RastPort arp;
    struct BitMap *sbm = scr->RastPort.BitMap;
    int cols = TILE_COUNT / ATLAS_TALL;
    char b[120];
    if (P96Base && p96GetBitMapAttr(sbm, P96BMA_ISP96)) {
        sprintf(b, "before the atlas (needs %lu KB)", (unsigned long)((ULONG)cols * 16 * ATLAS_TALL * 16 * p96GetBitMapAttr(sbm, P96BMA_BYTESPERPIXEL) >> 10));
        card_mem_log(scr, b);
    }
    atlas = AllocBitMap(cols * 16, ATLAS_TALL * 16, GetBitMapAttr(sbm, BMA_DEPTH), BMF_MINPLANES | BMF_DISPLAYABLE, sbm);   /* chipset: a friend of the interleaved screen, so one blit copies all planes of a tile */
    if (!atlas) { logmsg("atlas: AllocBitMap failed"); return 0; }
    sprintf(b, "atlas: allocated, planes in %s RAM, %d bytes per row", (TypeOfMem(atlas->Planes[0]) & MEMF_CHIP) ? "chip" : "other",
            (int)atlas->BytesPerRow);
    logmsg(b);
    WaitBlit();
    logmsg("atlas: blitter free");
    InitRastPort(&arp);
    arp.BitMap = atlas;
    if (planar && own_c2p && !dbg_atlas_direct && (GetBitMapAttr(atlas, BMA_DEPTH) == 4 || GetBitMapAttr(atlas, BMA_DEPTH) == 8) &&
        atlas_c2p_band(atlas, GetBitMapAttr(atlas, BMA_DEPTH), cols)) { logmsg("atlas: made in fast RAM, copied"); cols = 0; }
    for (int c = 0; c < cols; c++) {                    /* 64 tiles one below the other are 16 x 1024 pixels with a stride of 16 */
        UBYTE *src = tiles + (long)c * ATLAS_TALL * 256;
        if (planar && own_c2p && (GetBitMapAttr(atlas, BMA_DEPTH) == 4 || GetBitMapAttr(atlas, BMA_DEPTH) == 8)) {
            /* chipset: our c2p straight into the planes (the bitmap is ours, nobody else draws there). WriteChunkyPixels took
             * 5.4 s for the whole atlas in WinUAE (A3000, ECS 16 colours: a black screen that long at the start) */
            c2p16(atlas, GetBitMapAttr(atlas, BMA_DEPTH), src, 16, c * 16, 0, 16, ATLAS_TALL * 16, planar16 ? lut16 : NULL);
        } else if (planar) {                            /* chipset: bitplanes in chip RAM, the blitter copies the tiles; 16 colours: through lut16 */
            static UBYTE col16[16 * ATLAS_TALL * 16];
            if (planar16) { for (long i = 0; i < (long)sizeof col16; i++) col16[i] = lut16[src[i]]; src = col16; }
            WriteChunkyPixels(&arp, c * 16, 0, c * 16 + 15, ATLAS_TALL * 16 - 1, src, 16);
        } else if (true_color) WriteLUTPixelArray(src, 0, 0, 16, &arp, ctable, c * 16, 0, 16, ATLAS_TALL * 16, CTABFMT_XRGB8);
        else WritePixelArray(src, 0, 0, 16, &arp, c * 16, 0, 16, ATLAS_TALL * 16, RECTFMT_LUT8);
        if (c == 0) logmsg("atlas: first column drawn");
    }
    if (cols) logmsg("atlas: all columns drawn");
    WaitBlit();
    if (dbg_atlas_dump[0] && planar) {                  /* test: the planes as they are in chip RAM */
        BPTR f = Open((CONST_STRPTR)dbg_atlas_dump, MODE_NEWFILE);
        if (f) {
            for (int p = 0; p < atlas->Depth; p++)
                for (int y = 0; y < atlas->Rows; y++) Write(f, atlas->Planes[p] + (long)y * atlas->BytesPerRow, GetBitMapAttr(atlas, BMA_WIDTH) / 8);
            Close(f);
        }
    }
    cols = TILE_COUNT / ATLAS_TALL;
    sprintf(b, "atlas: %dx%d, depth %ld", cols * 16, ATLAS_TALL * 16, (long)GetBitMapAttr(atlas, BMA_DEPTH));
    logmsg(b);
    atlas_where(scr, "after drawing it");
    return 1;
}

static void atlas_blit(struct RastPort *rp, int col, int row, int tile)
{
    BltBitMapRastPort(atlas, (tile / ATLAS_TALL) * 16, (tile % ATLAS_TALL) * 16, rp, TB_W + col * 16, BAR_H + row * 16, 16, 16, 0xC0);
}

/* BLIT=auto: the ways to measure, one per phase. Always the atlas first, then without it: RTG WritePixelArray; chipset our
 * c2p with 16 pixels, on a 68040/060 also with 32 pixels (one long per plane: may win where the chip bus is 32 bits wide; on
 * a 68020/030 it lost everywhere), and WriteChunkyPixels. Measured on real hardware, ECS, 4 planes, per 16x16 cell: A500
 * 68030/40 our c2p 409 us, WriteChunkyPixels 953 us; A2000 68060/50 182 against 310 us; but large areas are equal on the
 * A2000, and other machines may differ, so it is measured. C2P=16/32 fixes the width, BLIT=wcp leaves c2p out. */
enum { AK_ATLAS, AK_C2P, AK_C2P32, AK_WCP, AK_MERGE };
static int auto_kind[5], auto_nkinds;
static int c2p_forced;                                    /* C2P=16 / C2P=32 given: no measuring of the width */
static void auto_kinds(void)                              /* the list, made once (the phases change own_c2p and c2p_wide) */
{
    if (auto_nkinds) return;
    auto_kind[auto_nkinds++] = AK_ATLAS;
    auto_kind[auto_nkinds++] = AK_C2P;                    /* RTG: wpa */
    if (planar && own_c2p && !c2p_forced && !c2p_wide && (SysBase->AttnFlags & AFF_68040)) auto_kind[auto_nkinds++] = AK_C2P32;
    if (planar && own_c2p) auto_kind[auto_nkinds++] = AK_WCP;
    if (!planar && !merge_given) auto_kind[auto_nkinds++] = AK_MERGE;   /* RTG: wpa as one rectangle (see AUTO_MERGE) */
}
static const char *auto_name(int kind)
{
    return kind == AK_ATLAS ? "atlas" : kind == AK_C2P ? (!planar ? "wpa" : c2p_wide && c2p_forced ? "c2p 32 pixels" : "c2p 16 pixels")
         : kind == AK_C2P32 ? "c2p 32 pixels" : kind == AK_MERGE ? "wpa merged" : "WriteChunkyPixels";
}
static int c2p_wide_default;                              /* the width outside the C2P32 phase */
static void auto_use(int kind)                            /* set up the drawing for this way (the atlas phase: c2p for the rest) */
{
    if (!merge_given) {
        int m = kind == AK_MERGE ? AUTO_MERGE : 0;
        if (m && !merge_waste) full_redraw = 1;           /* unchanged cells go out too now: the frame buffer must hold them (it does not follow scrolling with merge 0) */
        merge_waste = m;
    }
    if (!planar) return;
    own_c2p = kind != AK_WCP;
    c2p_wide = kind == AK_C2P32 ? 1 : c2p_wide_default;
}
/* one frame of the tile view was sent: cells changed cells in us microseconds */
static void auto_step(int cells, long us)
{
    char b[320];
    if (cells <= 0 || cells > AUTO_MAX_CELLS) return;
    if (us > (long)cells * 5000L) return;                 /* over 5 ms a cell: an open menu or requester held the layers (an A500 needs about 1 ms) */
    auto_kinds();
    auto_us[auto_phase] += us; auto_cells[auto_phase] += cells; auto_frames[auto_phase]++;
    if (auto_frames[auto_phase] < AUTO_FRAMES || auto_cells[auto_phase] < AUTO_CELLS) return;
    if (auto_phase + 1 < auto_nkinds) { auto_phase++; auto_use(auto_kind[auto_phase]); return; }
    {   long t[5]; int best = -1, rest = -1;              /* tenths of a microsecond per cell; -1: not measured. rest: best without the atlas */
        for (int i = 0; i < auto_nkinds; i++) {
            t[i] = auto_cells[i] ? auto_us[i] * 10 / auto_cells[i] : -1;
            if (t[i] < 0 || (i == 0 && !atlas)) continue;
            if (best < 0 || t[i] < t[best]) best = i;
            if (i > 0 && auto_kind[i] != AK_MERGE && (rest < 0 || t[i] < t[rest])) rest = i;   /* merged: only on its own, not for the atlas's other cells */
        }
        if (rest < 0) rest = 1;
        if (best < 0) best = rest;
        /* merged needs the frame buffer to follow every scroll step (a 640x480 view: +20 ms a step on an emulated 68030/25,
         * 33 -> 53 ms), so it must save a lot on the other frames: at most half the time per cell of the best other way */
        if (auto_kind[best] == AK_MERGE) {
            int other = -1;
            for (int i = 0; i < auto_nkinds; i++)
                if (t[i] >= 0 && i != best && !(i == 0 && !atlas) && (other < 0 || t[i] < t[other])) other = i;
            if (other >= 0 && t[best] * 2 > t[other]) best = other;
        }
        strcpy(b, "blit auto:");
        for (int i = 0; i < auto_nkinds; i++)
            if (t[i] >= 0) sprintf(b + strlen(b), " %s %ld.%ld us/cell (%ld cells, %ld frames),", auto_name(auto_kind[i]), t[i] / 10, t[i] % 10, auto_cells[i], auto_frames[i]);
        sprintf(b + strlen(b), " using %s", auto_name(auto_kind[best]));
        if (best == 0 && planar) sprintf(b + strlen(b), " (other cells: %s)", auto_name(auto_kind[rest]));
        logmsg(b);
        atlas_where(g_scr, "after the measurement");     /* the atlas was the source of blits for 100 frames: has P96 moved it? */
        auto_use(auto_kind[best == 0 ? rest : best]);      /* the way for everything the atlas does not copy */
        if (auto_kind[rest] == AK_C2P32) c2p_wide = 1;
        if (best == 0) blit_mode = BM_ATLAS;
        else { blit_mode = BM_WPA; if (atlas) { WaitBlit(); FreeBitMap(atlas); atlas = NULL; } }
    }
}

static void blit(struct RastPort *rp, int x, int y, int w, int h)       /* main window: same coordinates */
{
    blit_buf(fb, SCR_W, x, y, rp, x, y, w, h);
}

/* ---- panel windows: open, close, redraw ---- */
static struct Screen *g_scr;
static struct Window *main_window_ptr;
static int map_data_loops = -1000;
static struct MsgPort *idcmp_port;           /* one message port for all windows */
static struct Menu *g_menu;                  /* the menu strip is attached to every window */
static char screen_title[120] = "Micropolis";

static void close_window_safely(struct Window *w)
{
    struct IntuiMessage *m;
    struct Node *succ;
    if (g_menu) ClearMenuStrip(w);
    Forbid();
    for (m = (struct IntuiMessage *)w->UserPort->mp_MsgList.lh_Head; (succ = m->ExecMessage.mn_Node.ln_Succ);
         m = (struct IntuiMessage *)succ) {
        if (m->IDCMPWindow == w) { Remove((struct Node *)m); ReplyMsg((struct Message *)m); }
    }
    w->UserPort = NULL;
    ModifyIDCMP(w, 0);
    Permit();
    CloseWindow(w);
}

static int panel_index(const struct Window *w)
{
    for (int i = 0; i < NPANELS; i++) if (panels[i].win == w) return i;
    return -1;
}

static void panel_render(int i)
{
    struct panel *p = &panels[i];
    struct Window *w = p->win;
    if (!w) return;
    if (i == P_MAP) {                                    /* keep the overlay data fresh */
        if (map_dirty || sim_loops - map_data_loops >= 16) { map_refresh(); map_dirty = 0; map_data_loops = sim_loops; }
        map_view_x = view_x; map_view_y = view_y;
    }
    if (i == P_EVAL) {                                   /* drawn with the screen's font straight into the window */
        int pf = PEN_BAR, pt = PEN_TEXT, pr = PEN_V_RED, pg = PEN_V_LGREEN, py = PEN_V_YELLOW, pb = PEN_V_LBLUE;
        if (planar16) { pf = lut16[pf]; pt = lut16[pt]; pr = lut16[pr]; pg = lut16[pg]; py = lut16[py]; pb = lut16[pb]; }
        eval_pens(pf, pt, pr, pg, py, pb);
        eval_render(w);
        return;
    }
    if (i == P_QUERY) {                                  /* the same: the screen's font, the values in dark fields */
        int pf = PEN_BAR, pt = PEN_TEXT, pg = PEN_V_LGREEN, py = PEN_V_YELLOW, pr = PEN_V_RED;
        if (planar16) { pf = lut16[pf]; pt = lut16[pt]; pg = lut16[pg]; py = lut16[py]; pr = lut16[pr]; }
        query_pens(pf, pt, pg, py, pr);
        query_render(w, query_f);
        return;
    }
    if (i == P_GRAPH) {                                  /* the same: the screen's font, the curves in a dark field */
        int pf = PEN_BAR, pgr = PEN_BTN, ps[6] = { PEN_V_LGREEN, PEN_V_LBLUE, PEN_V_YELLOW, PEN_TEXT, PEN_V_RED, PEN_V_ORANGE };
        if (planar16) { pf = lut16[pf]; pgr = lut16[pgr]; for (int k = 0; k < 6; k++) ps[k] = lut16[ps[k]]; }
        graph_pens(pf, pgr, ps);
        graph_render(w);
        return;
    }
    if (i == P_NOTICE) {                                 /* the same: the screen's font, a dark field for the text */
        int pf = PEN_BAR, pt = PEN_TEXT;
        if (planar16) { pf = lut16[pf]; pt = lut16[pt]; }
        notice_pens(pf, pt);
        notice_render(w);
        return;
    }
    p->draw();
    blit_buf(scratch, SCRATCH_STRIDE, p->ox, p->oy, w->RPort, w->BorderLeft, w->BorderTop, p->w, p->h);
}

static void panel_open(int i)
{
    struct panel *p = &panels[i];
    int sw = g_scr->Width, sh = g_scr->Height, bar = g_scr->BarHeight + 1;
    int x, y;
    struct Gadget *gl = NULL;
    if (i == P_EVAL) { eval_size(g_scr, &p->w, &p->h); gl = eval_gadgets(g_scr); }   /* GadTools: Close button */
    if (i == P_NOTICE) { notice_size(g_scr, &p->w, &p->h); gl = notice_gadgets(g_scr); }   /* GadTools: Continue button */
    if (i == P_GRAPH) { graph_size(g_scr, &p->w, &p->h); gl = graph_gadgets(g_scr); }   /* GadTools: range, series, Close */
    if (i == P_QUERY) query_size(g_scr, &p->w, &p->h);
    if (p->placement == 1) { x = sw - p->w - 24; y = bar + 40; }
    else if (p->placement == 2) { x = sw - p->w - 24; y = sh - p->h - 40; }
    else { x = (sw - p->w - 8) / 2; y = bar + (sh - bar - p->h - 24) / 2; }
    if (i < N_WINPOS && pref_wx[i] >= 0) { x = pref_wx[i]; y = pref_wy[i]; }      /* where the user left it */
    if (x > sw - p->w - 8) x = sw - p->w - 8;
    if (y > sh - p->h - 24) y = sh - p->h - 24;
    if (x < 0) x = 0;
    if (y < bar) y = bar;
    p->win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)g_scr, WA_Left, x, WA_Top, y,
                            WA_InnerWidth, p->w, WA_InnerHeight, p->h, WA_Title, (ULONG)T(p->title),
                            WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_NewLookMenus, TRUE,
                            WA_SimpleRefresh, TRUE, WA_ReportMouse, p->wants_move ? TRUE : FALSE,
                            gl ? WA_Gadgets : TAG_IGNORE, (ULONG)gl, WA_IDCMP, 0, TAG_DONE);
    if (!p->win) { *p->visible = 0; if (i == P_EVAL) eval_free_gadgets(); if (i == P_NOTICE) notice_free_gadgets(); if (i == P_GRAPH) graph_free_gadgets(); return; }
    p->win->UserPort = idcmp_port;
    ModifyIDCMP(p->win, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MENUPICK | IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW |
                        (p->wants_move ? IDCMP_MOUSEMOVE : 0) | (gl ? BUTTONIDCMP | MXIDCMP | CHECKBOXIDCMP : 0));
    if (gl) GT_RefreshWindow(p->win, NULL);
    if (g_menu) SetMenuStrip(p->win, g_menu);
    SetWindowTitles(p->win, (UBYTE *)-1, (UBYTE *)screen_title);
    *p->dirty = 1;
}

static void panel_close(int i)
{
    struct panel *p = &panels[i];
    if (!p->win) return;
    if (i < N_WINPOS && i != P_NOTICE) { pref_wx[i] = p->win->LeftEdge; pref_wy[i] = p->win->TopEdge; }
    close_window_safely(p->win);
    p->win = NULL;
    if (i == P_EVAL) eval_free_gadgets();
    if (i == P_NOTICE) notice_free_gadgets();
    if (i == P_GRAPH) graph_free_gadgets();
}

/* opens, closes and redraws the panel windows according to the flags; called every loop */
static void sync_panels(void)
{
    for (int i = 0; i < NPANELS; i++) {
        struct panel *p = &panels[i];
        if (*p->visible && !p->win) panel_open(i);
        else if (!*p->visible && p->win) panel_close(i);
        if (i == P_MAP && p->win && (view_x != map_view_x || view_y != map_view_y || map_dirty || sim_loops - map_data_loops >= 16))
            *p->dirty = 1;                               /* the view frame moved, or the data is old */
        if (i == P_NOTICE && p->win && *p->dirty) {        /* another notice while one is shown: its text may need another size */
            int nw, nh;
            notice_size(g_scr, &nw, &nh);
            if (nw != p->w || nh != p->h) { panel_close(i); panel_open(i); }
        }
        if (p->win && *p->dirty) { *p->dirty = 0; panel_render(i); }
    }
}

static void set_screen_title(const char *t)
{
    if (!strcmp(t, screen_title)) return;
    if (debug_log) { char lb[160]; sprintf(lb, "title: %.140s", t); logmsg_t(lb); }
    strncpy(screen_title, t, sizeof screen_title - 1);
    screen_title[sizeof screen_title - 1] = 0;
    if (g_scr) {
        if (main_window_ptr) SetWindowTitles(main_window_ptr, (UBYTE *)-1, (UBYTE *)screen_title);
        for (int i = 0; i < NPANELS; i++) if (panels[i].win) SetWindowTitles(panels[i].win, (UBYTE *)-1, (UBYTE *)screen_title);
    }
}

static struct timeval t_a;
static long elapsed_us(void)
{
    struct timeval t_b;
    gettimeofday(&t_b, NULL);
    return (long)(t_b.tv_sec - t_a.tv_sec) * 1000000L + (long)(t_b.tv_usec - t_a.tv_usec);
}

/* residential / commercial / industrial demand bars in the status bar (what the city needs) */
#define DEM_BAR_W 20                          /* in the tool palette, below the last icons (#49): three bars ... */
#define DEM_BAR_X(k) (25 + (k) * 33)          /* ... spread over the dark field (x 6..121) */
#define DEM_LINE_X0 18
#define DEM_LINE_X1 117
/* Below the icons: the demand display, then the seven buttons. The full display is 52 pixels high; when that does not fit
 * (the classic icons end lower: at 640x480 only 63 pixels are left) a compact one of 30 pixels is used. Nothing is drawn
 * outside the picture (on a 640x400 chipset screen the classic layout has no room for either). */
#define DEM_H_FULL 52
#define DEM_H_SMALL 30
static int icons_bottom(void)
{
    int b = 0;
    for (int i = 0; i < NTOOLS; i++) if (tool_y(i) + tool_h(i) > b) b = tool_y(i) + tool_h(i);
    return BAR_H + b;
}
static int dem_compact(void)          /* the flat demand display: when the full one leaves no room for the speed buttons, or for the mini map (see mini_step) */
{
    int full = icons_bottom() + 14 + DEM_H_FULL + 8 + BTN_H, flat = icons_bottom() + 4 + DEM_H_SMALL + 4 + BTN_H;
    if (full > SCR_H) return 1;
    return SCR_H - full - 6 < WORLD_Y / 2 + 2 && SCR_H - flat - 6 >= WORLD_Y / 2 + 2;
}
static int dem_h(void) { return dem_compact() ? DEM_H_SMALL : DEM_H_FULL; }
static int dem_y(void) { return icons_bottom() + (dem_compact() ? 4 : 14); }      /* top of the demand display (fb coordinates) */
static int btn_y(void) { return dem_y() + dem_h() + (dem_compact() ? 4 : 8); }
static int dem_fits(void) { return dem_y() + dem_h() <= SCR_H; }
static int dem_pad(void) { return dem_compact() ? 1 : 5; }               /* the dark field starts this much above the display: room above the bars */
/* the mini map below the speed buttons: the whole city in zone colours, a white frame around the part on the screen; a
 * click or drag in it scrolls there. One pixel per tile where there is room (120 x 100), one per 2 x 2 tiles at 640 x 480,
 * none when even that does not fit. Drawn again once a game month, after a stroke of a tool and when the view stopped
 * moving (not during scrolling: that would cost every scroll step a blit). */
static int mini_dirty = 1, mini_drag, mini_vx = -1, mini_vy = -1, mini_still;
static int mini_frame_only, mini_cached;
static int dbg_minidrag;                    /* only the frame moved: the map pixels come from mini_cache */
static UBYTE mini_cache[WORLD_X * WORLD_Y];
static int mini_blink = 1, mini_problems, mini_rmb, dbg_mini_steady;          /* problems view: marks shown, how many; right button trapped over the map */
static long mini_month = -1;
static struct timeval mini_tick;                           /* last redraw of the problems view (blinking) */
static int mini_step(void)
{
    int top = btn_y() + BTN_H, room = SCR_H - top - 6;
    if (top > SCR_H) return 0;
    return room >= WORLD_Y + 2 ? 1 : room >= WORLD_Y / 2 + 2 ? 2 : 0;
}
static int mini_rect(int *x, int *y, int *w, int *h)        /* the map's pixels (without the frame); 0 if not shown */
{
    int s = mini_step(), top = btn_y() + BTN_H;
    if (!s) return 0;
    *w = WORLD_X / s; *h = WORLD_Y / s;
    *x = (TB_W - 1 - *w) / 2; *y = top + (SCR_H - top - *h) / 2;
    return s;
}
static void draw_mini(void)
{
    int x, y, w, h, s = mini_rect(&x, &y, &w, &h);
    if (!s) return;
    if (mini_frame_only && mini_cached)                      /* the view moved (dragging in the mini map): the map as it was, a new frame */
        for (int j = 0; j < h; j++) memcpy(fb + (y + j) * SCR_W + x, mini_cache + j * w, (size_t)w);
    else {
        mini_problems = map_mini(fb + y * SCR_W + x, SCR_W, s, mini_blink);
        for (int j = 0; j < h; j++) memcpy(mini_cache + j * w, fb + (y + j) * SCR_W + x, (size_t)w);
        mini_cached = 1;
    }
    mini_frame_only = 0;
    tb_bevel(x - 1, y - 1, x + w, y + h, 0);
    {   int fx0 = x + view_x / s, fy0 = y + view_y / s, fx1 = x + (view_x + VIEW_COLS) / s - 1, fy1 = y + (view_y + VIEW_ROWS) / s - 1;
        if (fx1 > x + w - 1) fx1 = x + w - 1;
        if (fy1 > y + h - 1) fy1 = y + h - 1;
        memset(fb + fy0 * SCR_W + fx0, PEN_TEXT, (size_t)(fx1 - fx0 + 1));
        memset(fb + fy1 * SCR_W + fx0, PEN_TEXT, (size_t)(fx1 - fx0 + 1));
        for (int j = fy0; j <= fy1; j++) fb[j * SCR_W + fx0] = fb[j * SCR_W + fx1] = PEN_TEXT;
    }
    mini_vx = view_x; mini_vy = view_y;
}
static void mini_next_view(void)                            /* the next view; its name in the status line */
{
    mini_view = (mini_view + 1) % MINI_VIEWS;
    mini_blink = 1; mini_tick.tv_sec = 0; mini_dirty = 1; mini_frame_only = 0; dirty = 1;
    snprintf(status_msg, sizeof status_msg, "%s: %s", T("Map"), T(mini_names[mini_view]));
    prefs_save();
}
static int mini_hit(int mx, int my, int *tx, int *ty)      /* mouse -> tile in the mini map (while dragging: the nearest one) */
{
    int x, y, w, h, s = mini_rect(&x, &y, &w, &h);
    if (!s) return 0;
    if (!mini_drag && (mx < x || mx >= x + w || my < y || my >= y + h)) return 0;
    if (mx < x) mx = x;
    if (mx >= x + w) mx = x + w - 1;
    if (my < y) my = y;
    if (my >= y + h) my = y + h - 1;
    *tx = (mx - x) * s + s / 2; *ty = (my - y) * s + s / 2;
    return 1;
}

static void draw_demand(void)
{
    static const UBYTE pen[3] = { PEN_V_LGREEN, PEN_V_LBLUE, PEN_V_YELLOW };
    static const char *const lett[3] = { "R", "C", "I" };
    int v[3] = { demand_r, demand_c, demand_i };
    int small = dem_compact(), dh = dem_h(), dy = dem_y();
    int y0 = dy + (small ? 15 : 22), hmax = small ? 10 : 16;               /* zero line, bar height for full demand */
    if (!dem_fits()) return;
    /* a dark field set into the panel, as wide as the frames of the icons; three bars of DEM_BAR_W pixels spread over it */
    tb_fill(TB_GRID_X0, dy - dem_pad(), TB_GRID_X1, dy + dh + 1, PEN_BAR);
    for (int x = DEM_LINE_X0 + (small ? 6 : 0); x <= DEM_LINE_X1; x++) fb[y0 * SCR_W + x] = PEN_TEXT;   /* the white line: above it demand (+), below it surplus (-) */
    for (int k = 0; k < 3; k++) {
        int h = (v[k] > 15 ? 15 : v[k] < -15 ? -15 : v[k]) * hmax / 15;
        int x0 = DEM_BAR_X(k), w = DEM_BAR_W;
        for (int y = 1; y <= (h > 0 ? h : -h); y++) {
            UBYTE *row = fb + (h > 0 ? y0 - y : y0 + y) * SCR_W + x0;
            memset(row, pen[k], w);
            if (!dem_3d) continue;
            /* 3D look, light from the top left: left side and top lighter, right side and bottom darker */
            if (h > 0 && y == h) memset(row, PEN_DEM_HI + k, w - 2);           /* top of a bar above the line */
            if (h < 0 && y == -h) memset(row + 2, PEN_DEM_LO + k, w - 2);      /* bottom of a bar below the line */
            row[0] = row[1] = PEN_DEM_HI + k;
            row[w - 2] = row[w - 1] = PEN_DEM_LO + k;
        }
    }
    gfx_target(fb, SCR_W);
    for (int k = 0; k < 3; k++) {                                         /* the letters in the colours of their bars */
        gfx_colors(pen[k], PEN_BAR);
        if (small) gfx_print(DEM_BAR_X(k) - 9, y0 + 4, lett[k]);           /* compact: left of the bars */
        else gfx_print(DEM_BAR_X(k) + DEM_BAR_W / 2 - 4, dy + 50, lett[k]);  /* full: centred below them */
    }
    if (!small) { gfx_colors(PEN_TEXT, PEN_BAR); gfx_print(9, dy + 18, "+"); gfx_print(9, dy + 33, "-"); }
    tb_bevel(TB_GRID_X0, dy - dem_pad(), TB_GRID_X1, dy + dh + 1, 0);
}

/* Small scroll steps: move the picture inside the RTG screen (graphics.library blit, no bus traffic from the CPU)
 * and redraw only the newly exposed row/column of tiles. Only used while no panel and no overview map covers the
 * view, otherwise the whole view is redrawn (see render_frame). */
static long scroll_us[4], scroll_n;
static int dbg_scrollcheck;
static void read_planar(struct Screen *sc, UBYTE *dst, int x, int y, int w, int h)   /* test: pens of a chipset screen (w a multiple of 16) */
{
    struct RastPort trp;
    InitRastPort(&trp);
    trp.BitMap = AllocBitMap(w, 1, GetBitMapAttr(sc->RastPort.BitMap, BMA_DEPTH), 0, NULL);
    if (!trp.BitMap) return;
    ReadPixelArray8(&sc->RastPort, x, y, x + w - 1, y + h - 1, dst, &trp);
    WaitBlit(); FreeBitMap(trp.BitMap);
}
static int dbg_scroll_dir = 1;                      /* test option scrollback: the scroll test goes left and up */                         /* test option scrollcheck: after the scroll test, compare the screen with a full redraw */                 /* DEBUG scroll test: E clock time for blit, fb copy, whole picture; steps */
static ULONG ec_now(void)                             /* E clock ticks (0 without timer.device), for DEBUG timings */
{
    struct EClockVal ev;
    if (!mp_timer_base) return 0;
    ReadEClock(&ev);
    return ev.ev_lo;
}
static long ec_us(ULONG t0)                           /* microseconds since t0 */
{
    struct EClockVal ev; ULONG f;
    if (!mp_timer_base) return 0;
    f = ReadEClock(&ev);
    return (long)((unsigned long long)(ev.ev_lo - t0) * 1000000ULL / f);
}

/* test option blittest (ToolType BLITTEST): how fast the graphics card copies by itself. In the picture of the city, a
 * 128 x 128 block 20 times: copied inside the screen (a card with its own blitter does that without the CPU), filled,
 * sent from fast RAM (our way, as in the game), and as 64 tiles from the atlas. The times go into the log; the picture
 * is drawn again afterwards. */
static int dbg_blit_test;
static void blit_test(struct Window *win)
{
    enum { S = 128, N = 20 };
    struct RastPort *rp = win->RPort;
    struct Screen *scr = win->WScreen;
    struct BitMap *sbm = scr->RastPort.BitMap;
    int x = TB_W + win->LeftEdge, y = BAR_H + win->TopEdge + 8;    /* screen coordinates of the block, in the city's picture */
    long us;
    ULONG t0;
    char b[200];
    if (!mp_timer_base) { logmsg("blittest: no timer.device"); return; }
    if (VIEW_COLS * 16 < S + 32 || VIEW_ROWS * 16 < S + 24) { logmsg("blittest: the picture is too small"); return; }
    if (P96Base && p96GetBitMapAttr(sbm, P96BMA_ISP96)) {
        snprintf(b, sizeof b, "blittest: screen %dx%d, %ld byte(s) per pixel, screen bitmap %s", (int)scr->Width, (int)scr->Height,
                 (long)p96GetBitMapAttr(sbm, P96BMA_BYTESPERPIXEL), p96GetBitMapAttr(sbm, P96BMA_ISONBOARD) ? "in the card's memory" : "NOT in the card's memory");
        logmsg(b);
        card_mem_log(scr, "at the blit test");
    } else logmsg("blittest: chipset screen (no P96 bitmap)");
    WaitBlit();

    t0 = ec_now();                                                  /* 1: inside the screen, 16 pixels to the right */
    for (int i = 0; i < N; i++) BltBitMap(sbm, x, y, sbm, x + 16, y, S, S, 0xc0, 0xff, NULL);
    WaitBlit();
    us = ec_us(t0);
    snprintf(b, sizeof b, "blittest: screen to screen %ld us per %dx%d block (%ld ns/pixel)", us / N, S, S, us * 1000 / ((long)N * S * S));
    logmsg(b);

    t0 = ec_now();                                                  /* 2: fill */
    SetAPen(rp, 0);
    for (int i = 0; i < N; i++) RectFill(&scr->RastPort, x, y, x + S - 1, y + S - 1);
    WaitBlit();
    us = ec_us(t0);
    snprintf(b, sizeof b, "blittest: fill %ld us per block (%ld ns/pixel)", us / N, us * 1000 / ((long)N * S * S));
    logmsg(b);

    t0 = ec_now();                                                  /* 3: from fast RAM, the way the game sends cells now */
    for (int i = 0; i < N; i++) blit_buf(fb, SCR_W, TB_W, BAR_H + 8, rp, TB_W, BAR_H + 8, S, S);
    WaitBlit();
    us = ec_us(t0);
    snprintf(b, sizeof b, "blittest: from fast RAM (%s) %ld us per block (%ld ns/pixel)", blit_mode == BM_ATLAS ? "atlas mode, other cells" : "wpa",
             us / N, us * 1000 / ((long)N * S * S));
    logmsg(b);

    t0 = ec_now();                                                  /* 3b: the same as 64 single tiles: the fixed cost of a call */
    for (int i = 0; i < N; i++)
        for (int t = 0; t < 64; t++) blit_buf(fb, SCR_W, TB_W + (t & 7) * 16, BAR_H + 8 + (t >> 3) * 16, rp, TB_W + (t & 7) * 16, BAR_H + 8 + (t >> 3) * 16, 16, 16);
    WaitBlit();
    {   long us1 = ec_us(t0), per = us1 / (N * 64L), blk = us / N;  /* us: the 128 x 128 blocks of step 3 */
        snprintf(b, sizeof b, "blittest: from fast RAM as 64 tiles %ld us per block, %ld us per tile; so about %ld us per call and %ld ns per pixel",
                 us1 / N, per, (64 * per - blk) / 63 > 0 ? (64 * per - blk) / 63 : 0, (blk - (64 * per - blk) / 63) * 1000 / (S * S) > 0 ? (blk - (64 * per - blk) / 63) * 1000 / (S * S) : 0);
        logmsg(b);
    }

    if (atlas) {                                                    /* 4: 64 tiles out of the atlas */
        int onb = P96Base && p96GetBitMapAttr(atlas, P96BMA_ISP96) && p96GetBitMapAttr(atlas, P96BMA_ISONBOARD);
        t0 = ec_now();
        for (int i = 0; i < N; i++)
            for (int t = 0; t < 64; t++) BltBitMap(atlas, (t & 7) * 16, (t >> 3) * 16, sbm, x + (t & 7) * 16, y + (t >> 3) * 16, 16, 16, 0xc0, 0xff, NULL);
        WaitBlit();
        us = ec_us(t0);
        snprintf(b, sizeof b, "blittest: atlas (%s) %ld us per block of 64 tiles, %ld us per tile (%ld ns/pixel)",
                 onb ? "in the card's memory" : P96Base && p96GetBitMapAttr(atlas, P96BMA_ISP96) ? "NOT in the card's memory" : "chip RAM",
                 us / N, us / (N * 64L), us * 1000 / ((long)N * S * S));
        logmsg(b);
    } else logmsg("blittest: no atlas (BLIT=wpa, or BLIT=auto chose wpa)");
    full_redraw = 1;
}

static void scroll_by(struct RastPort *rp, int dx, int dy)
{
    static short old[MAX_ROWS][MAX_COLS];
    int sx = TB_W, sy = BAR_H, w = VIEW_COLS * 16, h = VIEW_ROWS * 16, tx = sx, ty = sy;
    if (dx > 0) { sx += dx * 16; w -= dx * 16; } else if (dx < 0) { tx -= dx * 16; w += dx * 16; }
    if (dy > 0) { sy += dy * 16; h -= dy * 16; } else if (dy < 0) { ty -= dy * 16; h += dy * 16; }
    ULONG t0 = ec_now();
    ClipBlit(rp, sx, sy, rp, tx, ty, w, h, 0xC0);
    scroll_us[0] += ec_us(t0); t0 = ec_now();
    /* fb moves along: it must match the screen everywhere, a merged rectangle also sends cells that did not change */
    /* The frame buffer only has to follow when cells that did not change are sent too: MERGE > 0 joins them into the
     * rectangles, and the test dump writes the whole picture. Otherwise only cells that render_frame draws again in full
     * (tile, vehicles, cursor, chalk) go to the screen, so the copy is not needed - on a 68030 it took about half of every
     * scroll step (377 KB at 800x600). */
    if (merge_waste == 0 && !dbg_dump[0]) ;
    /* All offsets and the width are multiples of 4 (TB_W, the screen width, 16-pixel cells), so the rows can go with
     * CopyMemQuick (long words; SetPatch speeds it up with MOVE16 on a 68040/060). It copies upwards, so it is only used
     * where that is safe: different rows, or the same row moved to the left; memmove otherwise. */
    else if (dy == 0 && dx < 0) for (int y = 0; y < h; y++) memmove(fb + (ty + y) * SCR_W + tx, fb + (sy + y) * SCR_W + sx, w);
    else if (ty <= sy) for (int y = 0; y < h; y++) CopyMemQuick(fb + (sy + y) * SCR_W + sx, fb + (ty + y) * SCR_W + tx, w);
    else for (int y = h - 1; y >= 0; y--) CopyMemQuick(fb + (sy + y) * SCR_W + sx, fb + (ty + y) * SCR_W + tx, w);
    scroll_us[1] += ec_us(t0); scroll_n++;
    if (planar) WaitBlit();                               /* the blitter must be done before the CPU writes bitplanes (WriteChunkyPixels) into the same memory */
    memcpy(old, shown, sizeof old);                       /* what each tile cell showed before */
    for (int r = 0; r < VIEW_ROWS; r++)
        for (int c = 0; c < VIEW_COLS; c++) {
            int or_ = r + dy, oc = c + dx;
            shown[r][c] = (or_ >= 0 && or_ < VIEW_ROWS && oc >= 0 && oc < VIEW_COLS) ? old[or_][oc] : -1;
        }
    for (int i = 0; i < n_prev_spr; i++) { prev_spr[i].x0 -= dx * 16; prev_spr[i].x1 -= dx * 16; prev_spr[i].y0 -= dy * 16; prev_spr[i].y1 -= dy * 16; }
    prev_cursor.x0 -= dx * 16; prev_cursor.x1 -= dx * 16; prev_cursor.y0 -= dy * 16; prev_cursor.y1 -= dy * 16;
}

/* Send the wanted cells of the tile view as few rectangles: runs of a row are joined across gaps of up to merge_waste cells,
 * and a run joins the rectangle above it when that adds at most merge_waste unwanted cells (every blit has a fixed cost). */
static void present_cells(struct RastPort *rp, UBYTE want[][MAX_COLS])
{
    struct mr { short c0, c1, r0, r1, area; };          /* cells, inclusive; area = cells already inside */
    struct mr open[MAX_COLS * 2], next[MAX_COLS * 2];
    int n_open = 0;
    for (int row = 0; row <= VIEW_ROWS; row++) {
        struct { short c0, c1; char used; } run[MAX_COLS];
        int n_run = 0, n_next = 0;
        if (row < VIEW_ROWS)
            for (int col = 0; col < VIEW_COLS; ) {
                int c0;
                if (!want[row][col]) { col++; continue; }
                c0 = col;
                while (col < VIEW_COLS && want[row][col]) col++;
                if (merge_waste >= 0 && n_run && c0 - run[n_run - 1].c1 - 1 <= merge_waste) run[n_run - 1].c1 = col - 1;
                else { run[n_run].c0 = c0; run[n_run].c1 = col - 1; run[n_run].used = 0; n_run++; }
            }
        for (int i = 0; i < n_open; i++) {
            struct mr *o = &open[i];
            int k = -1;
            if (merge_waste >= 0)
                for (int j = 0; j < n_run && k < 0; j++) {
                    int c0, c1, span = run[j].c1 - run[j].c0 + 1;
                    if (run[j].used) continue;
                    c0 = o->c0 < run[j].c0 ? o->c0 : run[j].c0;
                    c1 = o->c1 > run[j].c1 ? o->c1 : run[j].c1;
                    if ((c1 - c0 + 1) * (o->r1 - o->r0 + 2) - o->area - span <= merge_waste) k = j;
                }
            if (k < 0) {                                     /* the rectangle ends here */
                blit(rp, TB_W + o->c0 * 16, BAR_H + o->r0 * 16, (o->c1 - o->c0 + 1) * 16, (o->r1 - o->r0 + 1) * 16);
                stats.calls++;
                continue;
            }
            run[k].used = 1;
            next[n_next] = *o;
            if (run[k].c0 < next[n_next].c0) next[n_next].c0 = run[k].c0;
            if (run[k].c1 > next[n_next].c1) next[n_next].c1 = run[k].c1;
            next[n_next].r1 = (short)row;
            next[n_next].area = (short)((next[n_next].c1 - next[n_next].c0 + 1) * (row - next[n_next].r0 + 1));
            n_next++;
        }
        for (int j = 0; j < n_run; j++) {                     /* runs that joined nothing start a rectangle */
            if (run[j].used) continue;
            next[n_next].c0 = run[j].c0; next[n_next].c1 = run[j].c1; next[n_next].r0 = next[n_next].r1 = (short)row;
            next[n_next].area = (short)(run[j].c1 - run[j].c0 + 1);
            n_next++;
        }
        memcpy(open, next, n_next * sizeof *open);
        n_open = n_next;
    }
}

/* time of day as "HH:MM" from the system clock (DateStamp: minutes since midnight, local time) */
static void clock_hhmm(char *out)
{
    struct DateStamp ds;
    long m;
    DateStamp(&ds);
    m = ds.ds_Minute;
    sprintf(out, "%02ld:%02ld", (m / 60) % 24, m % 60);
}

static void render_frame(struct Window *win)
{
    struct RastPort *rp = win->RPort;
    int blink = flagBlink > 0;
    struct rect cur_spr[MAX_SPR], cur;
    const UBYTE *spr_px[MAX_SPR];
    int spr_w[MAX_SPR], spr_h[MAX_SPR], n_spr = 0;
    int have_cursor;

    gettimeofday(&t_a, NULL);
    if (view_x != last_view_x || view_y != last_view_y) {
        int ddx = view_x - last_view_x, ddy = view_y - last_view_y;
        anim_hold = 12;                                          /* scrolling: no animation steps until it has been still for a moment */
        if (!full_redraw && !first_present && last_view_x >= 0 && panels_open() == 0 &&
            ddx >= -6 && ddx <= 6 && ddy >= -6 && ddy <= 6)
            scroll_by(rp, ddx, ddy);
        else
            full_redraw = 1;
        last_view_x = view_x; last_view_y = view_y;
    }
    if (full_redraw) {
        memset(redraw, 1, sizeof redraw);
        memset(shown, 0xff, sizeof shown);
        have_prev_cursor = 0; n_prev_spr = 0;
        full_redraw = 0;
    } else {
        memset(redraw, 0, sizeof redraw);
    }

    /* which cells changed? */
    static int coast_drawn = -1;
    int coast_now = 0, coast_moved = coast_drawn != coast_tick;
    memset(deco, 0, sizeof deco);

    for (int row = 0; row < VIEW_ROWS; row++) {
        for (int col = 0; col < VIEW_COLS; col++) {
            int mx = view_x + col, my = view_y + row, tile = 0;
            if (mx < WORLD_X && my < WORLD_Y) {
                tile = (unsigned short)Map[mx][my];
                if ((tile & LOMASK) >= TILE_COUNT) tile -= TILE_COUNT;
                if (blink && (tile & ZONEBIT) && !(tile & PWRBIT)) tile = LIGHTNINGBOLT;
                else tile &= LOMASK;
            }
            if (world_anim && !tileset_on && coast_has(tile)) { coast_now++; deco[row][col] = 1; if (coast_moved) redraw[row][col] = 1; }
            else if (world_anim && !tileset_on && wind_has(tile)) {                /* only trees a gust touches now or touched one step ago */
                int wx = mx << 4, wy = my << 4;
                coast_now++; deco[row][col] = 1;
                if (coast_moved && (wind_active(wx, wy, coast_tick) || wind_active(wx, wy, coast_drawn))) redraw[row][col] = 1;
            }
            if (tile != shown[row][col]) { redraw[row][col] = 1; shown[row][col] = tile; }
        }
    }

    coast_drawn = coast_tick; coast_seen = coast_now;

    /* moving things: redraw the cells under their old and new positions */
    for (SimSprite *sp = sim->sprite; sp && n_spr < MAX_SPR; sp = sp->next) {
        if (sprite_rect(sp, &cur_spr[n_spr], &spr_px[n_spr], &spr_w[n_spr], &spr_h[n_spr])) {
            mark_rect(&cur_spr[n_spr], 1);
            n_spr++;
        }
    }
    for (int i = 0; i < n_prev_spr; i++) mark_rect(&prev_spr[i], 0);
    have_cursor = cursor_rect(&cur);
    if (have_cursor) mark_rect(&cur, 1);
    if (have_prev_cursor) mark_rect(&prev_cursor, 0);

    ink_prepare();

    /* draw the tiles that changed */
    for (int row = 0; row < VIEW_ROWS; row++) {
        for (int col = 0; col < VIEW_COLS; col++) {
            if (!redraw[row][col]) continue;
            draw_tile(col, row, shown[row][col]);
            stats.tiles++;
        }
    }
    if (sim->overlay) ink_walk(1);
    for (int i = 0; i < n_spr; i++) draw_sprite(&cur_spr[i], spr_px[i], spr_w[i], spr_h[i]);
    if (have_cursor) draw_cursor(&cur);
    for (int i = 0; i < n_spr; i++) prev_spr[i] = cur_spr[i];
    n_prev_spr = n_spr;
    prev_cursor = cur; have_prev_cursor = have_cursor;

    if (toolbar_dirty_ext) { toolbar_dirty = 1; tb_label_only = 0; toolbar_dirty_ext = 0; }
    gfx_target(fb, SCR_W);
    if (toolbar_dirty) {
        draw_toolbar();
    }
    {   /* the status bar: drawn again when one of its texts changes */
        char key[200], clk[8];
        clock_hhmm(clk);
        snprintf(key, sizeof key, "%.16s|%.120s|%s", CityName ? CityName : "", status_msg, clk);
        if (strcmp(key, last_line1)) {
            draw_status(CityName ? CityName : "", status_msg, clk);
            strncpy(last_line1, key, sizeof last_line1 - 1); last_line1[sizeof last_line1 - 1] = 0; status_dirty = 1;
            if (debug_log) { char lb[160]; sprintf(lb, "status: %.140s", key); logmsg_t(lb); }
        }
    }
    if (toolbar_dirty && !tb_label_only) demand_dirty = 1;      /* the palette was cleared: draw the demand display again */
    if (demand_dirty) {
        draw_demand();
    }
    if (toolbar_dirty && !tb_label_only) mini_dirty = 1, mini_frame_only = 0;   /* the palette was cleared */
    if ((long)CityTime / 4 != mini_month) {                      /* a new game month */
        mini_month = (long)CityTime / 4; mini_dirty = 1; mini_frame_only = 0;
        if (panels[P_GRAPH].win) graph_plot(panels[P_GRAPH].win);    /* the history has a new value */
    }
    if (mini_dirty) draw_mini();
    mini_frame_only = 0;
    { long el = elapsed_us();
      stats.render_us += el;
      if (coast_moved) anim_slow = el > 60000 ? 1 : el < 30000 ? 0 : anim_slow;      /* an animation step that takes long: slow it down (with some hysteresis) */
    }

    /* send the changes to the screen */
    gettimeofday(&t_a, NULL);
    if (first_present) {
        blit(rp, 0, 0, SCR_W, SCR_H);
        first_present = 0;
    } else {
        static UBYTE want[MAX_ROWS][MAX_COLS];               /* cells that go from fb to the screen */
        int use_atlas = atlas && !(blit_mode == BM_AUTO && auto_phase >= 1), cells = 0;
        struct timeval tv0, tv1;
        gettimeofday(&tv0, NULL);
        for (int row = 0; row < VIEW_ROWS; row++)
            for (int col = 0; col < VIEW_COLS; col++) {
                int bare = redraw[row][col] && !deco[row][col];
                stats.bare += bare;
                cells += redraw[row][col];
                if (bare && use_atlas) { atlas_blit(rp, col, row, shown[row][col]); stats.calls++; stats.atlas++; want[row][col] = 0; }
                else want[row][col] = redraw[row][col];
            }
        present_cells(rp, want);
        if (blit_mode == BM_AUTO) {
            gettimeofday(&tv1, NULL);
            auto_step(cells, (long)(tv1.tv_sec - tv0.tv_sec) * 1000000L + (long)(tv1.tv_usec - tv0.tv_usec));
        }
        if (toolbar_dirty) { blit(rp, 0, BAR_H, TB_W, tb_label_only ? TB_LABEL_H : SCR_H - BAR_H); stats.calls++; }
        if (demand_dirty && dem_fits()) { blit(rp, TB_GRID_X0, dem_y() - dem_pad(), TB_GRID_X1 - TB_GRID_X0 + 1, dem_h() + dem_pad() + 2); stats.calls++; }
        if (status_dirty) { blit(rp, 0, 0, SCR_W, BAR_H); stats.calls++; }
        if (mini_dirty && !(toolbar_dirty && !tb_label_only)) {   /* (a full palette already went with the toolbar) */
            int x, y, w, h;
            if (mini_rect(&x, &y, &w, &h)) { blit(rp, x - 1, y - 1, w + 2, h + 2); stats.calls++; }
        }
    }
    stats.present_us += elapsed_us();

    toolbar_dirty = 0; tb_label_only = 0; status_dirty = 0; demand_dirty = 0; mini_dirty = 0;

    if (++stats.frames >= 200) {                     /* performance log for tuning on slow machines */
        char b[200];
        sprintf(b, "perf: %ld frames, render %ld us/frame, %ld tiles/frame, %ld KB blit/frame; %ld sim steps, %ld us/step",
                stats.frames, stats.render_us / stats.frames, stats.tiles / stats.frames,
                stats.bytes / stats.frames / 1024, stats.sim_steps, stats.sim_steps ? stats.sim_us / stats.sim_steps : 0L);
        logmsg(b);
        /* present: time to send the changes to the screen (bus); bare: blitted cells that show only their tile, the part a tile
         * set kept in the graphics card's memory could copy on the card instead (pixels: times bytes per pixel on deep screens) */
        sprintf(b, "perf: blit=%s merge=%d: present %ld us/frame, %ld blits/frame (%ld atlas), %ld bare tiles/frame (%ld of %ld pixels)",
                blit_mode == BM_AUTO ? (auto_nkinds ? auto_name(auto_kind[auto_phase]) : "auto") :
                planar && blit_mode == BM_WPA ? (own_c2p ? (c2p_wide ? "c2p32" : "c2p16") : "wcp") : blit_name[blit_mode], merge_waste, stats.present_us / stats.frames, stats.calls / stats.frames,
                stats.atlas / stats.frames, stats.bare / stats.frames, stats.bare * 256 / stats.frames, stats.bytes / stats.frames);
        logmsg(b);
        {   /* main loop: passes and frames per second, and how often it went on without waiting for the vertical blank */
            struct timeval t;
            long ms;
            gettimeofday(&t, NULL);
            ms = (long)(t.tv_sec - stats_t0.tv_sec) * 1000L + (long)(t.tv_usec - stats_t0.tv_usec) / 1000L;
            if (stats_t0.tv_sec && ms > 0) {
                sprintf(b, "perf: %ld.%ld s: %ld frames/s, %ld loops/s, %ld of %ld loops without waiting for the vertical blank",
                        ms / 1000, (ms % 1000) / 100, stats.frames * 1000 / ms, stats.loops * 1000 / ms, stats.no_wait, stats.loops);
                logmsg(b);
            }
            stats_t0 = t;
        }
        memset(&stats, 0, sizeof stats);
    }
}

/* ---------- menus and commands ---------- */
enum { CMD_NEW = 1, CMD_LOAD, CMD_SAVE, CMD_SAVEAS, CMD_QUIT,
       CMD_PAUSE = 10, CMD_SLOW, CMD_MEDIUM, CMD_FAST, CMD_TURTLE,
       CMD_AUTOBULLDOZE = 20, CMD_AUTOBUDGET, CMD_DISASTERS, CMD_SOUND, CMD_ASKMODE, CMD_AUTOGO, CMD_ANIM, CMD_MSGS, CMD_NOTICES, CMD_OVERLAY, CMD_LEVEL = 60, CMD_SPEAK = 65, CMD_STARTMENU = 66, CMD_CLASSIC = 67, CMD_LANG = 70, CMD_AMBIENT = 75, CMD_WORLDANIM = 77, CMD_SETTINGS = 78, CMD_UNDO = 79, CMD_REDO = 80, CMD_TILESET = 120, CMD_IMPORTSET = 140, CMD_SETICONS = 141, CMD_TEMPLATE = 142, CMD_TEMPLATE_IN = 143, CMD_TEMPLATE16 = 144, CMD_DELSET = 145,
       CMD_ABOUT = 44, CMD_HELP = 45, CMD_PLAYSCEN = 46, CMD_SCEN = 200, CMD_BUDGET = 40, CMD_MAP = 41, CMD_EVAL = 42, CMD_GRAPHS = 43, CMD_MAPMODE = 100,
       CMD_FIRE = 30, CMD_FLOOD, CMD_TORNADO, CMD_QUAKE, CMD_MONSTER, CMD_MELTDOWN };

static struct NewMenu newmenu[128];                     /* the menus have about 70 entries, plus up to TS_MAX graphics sets */
static int nmenu;
static unsigned mi_excl;                       /* mutual-exclude mask for the next item (GadTools: bit n = item n of the same menu) */
static void mi(UBYTE type, const char *label, const char *key, UWORD flags, int id)
{
    if (nmenu >= (int)(sizeof newmenu / sizeof newmenu[0]) - 1) return;     /* never overrun the table */
    struct NewMenu *n = &newmenu[nmenu++];
    n->nm_Type = type; n->nm_Label = (STRPTR)label; n->nm_CommKey = (STRPTR)key;
    n->nm_Flags = flags; n->nm_MutualExclude = mi_excl; mi_excl = 0; n->nm_UserData = (APTR)(long)id;
}

static struct Menu *make_menus(struct Screen *scr, APTR *vi_out)
{
    APTR vi = GetVisualInfoA(scr, NULL);
    struct Menu *menu;
    nmenu = 0;
    mi(NM_TITLE, T("Project"), NULL, 0, 0);
    mi(NM_ITEM, T("Help..."), NULL, 0, CMD_HELP);
    mi(NM_ITEM, T("About Micropolis..."), NULL, 0, CMD_ABOUT);
    mi(NM_ITEM, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_ITEM, T("Play scenario..."), NULL, 0, CMD_PLAYSCEN);
    mi(NM_ITEM, T("New City"), NULL, 0, CMD_NEW);
    mi(NM_ITEM, T("Load City..."), "L", 0, CMD_LOAD);
    mi(NM_ITEM, T("Save City"), "S", 0, CMD_SAVE);
    mi(NM_ITEM, T("Save City As..."), NULL, 0, CMD_SAVEAS);
    mi(NM_ITEM, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_ITEM, T("Settings..."), "P", 0, CMD_SETTINGS);   /* game, messages, start, display and sound: one window (settings_window) */
    mi(NM_ITEM, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_ITEM, T("Undo"), "U", 0, CMD_UNDO);
    mi(NM_ITEM, T("Redo"), "Z", 0, CMD_REDO);
    mi(NM_ITEM, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_ITEM, T("Quit"), "Q", 0, CMD_QUIT);
    mi(NM_TITLE, T("Speed"), NULL, 0, 0);
    mi_excl = 0x1e; mi(NM_ITEM, T("Pause"), "0", CHECKIT | (speed_level() == 0 ? CHECKED : 0), CMD_PAUSE);      /* the check mark shows the speed (#48) */
    mi_excl = 0x1d; mi(NM_ITEM, T("Turtle"), "1", CHECKIT | (speed_level() == 1 ? CHECKED : 0), CMD_TURTLE);
    mi_excl = 0x1b; mi(NM_ITEM, T("Slow"), "2", CHECKIT | (speed_level() == 2 ? CHECKED : 0), CMD_SLOW);
    mi_excl = 0x17; mi(NM_ITEM, T("Medium"), "3", CHECKIT | (speed_level() == 3 ? CHECKED : 0), CMD_MEDIUM);
    mi_excl = 0x0f; mi(NM_ITEM, T("Fast"), "4", CHECKIT | (speed_level() == 4 ? CHECKED : 0), CMD_FAST);
    mi(NM_TITLE, T("Display"), NULL, 0, 0);
    mi(NM_ITEM, T("Graphics set"), NULL, 0, 0);               /* Micropolis and the sets imported from the original SimCity disks */
    {   int n = 1 + tileset_count();
        for (int i = 0; i < n; i++) {
            mi_excl = ((1u << n) - 1) & ~(1u << i);
            mi(NM_SUB, i ? tileset_name(i - 1) : "Micropolis", NULL, CHECKIT | (tileset_cur == i - 1 ? CHECKED : 0), CMD_TILESET + i);
        }
    }
    mi(NM_ITEM, T("Manage graphics sets"), NULL, 0, 0);       /* import, the tile templates for own sets, delete */
    mi(NM_SUB, T("Import from SimCity disk..."), NULL, 0, CMD_IMPORTSET);
    mi(NM_SUB, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_SUB, T("Save tile template for AGA/RTG..."), NULL, 0, CMD_TEMPLATE);
    mi(NM_SUB, T("Save tile template for ECS..."), NULL, 0, CMD_TEMPLATE16);
    mi(NM_SUB, T("Read painted template..."), NULL, 0, CMD_TEMPLATE_IN);
    mi(NM_SUB, (const char *)NM_BARLABEL, NULL, 0, 0);
    mi(NM_SUB, T("Delete graphics set..."), NULL, tileset_count() > 0 ? 0 : NM_ITEMDISABLED, CMD_DELSET);   /* imported or own ones: Micropolis itself cannot be deleted */
    mi(NM_TITLE, T("Windows"), NULL, 0, 0);
    mi(NM_ITEM, T("Budget..."), "B", 0, CMD_BUDGET);
    mi(NM_ITEM, T("Evaluation..."), "E", 0, CMD_EVAL);
    mi(NM_ITEM, T("Graphs..."), "G", 0, CMD_GRAPHS);
    mi(NM_TITLE, T("Map"), NULL, 0, 0);
    mi(NM_ITEM, T("Map window on/off"), NULL, 0, CMD_MAP);   /* Amiga+M belongs to the system: plain M instead */
    mi(NM_ITEM, T("Next overlay"), "C", 0, CMD_OVERLAY);
    mi(NM_ITEM, (const char *)NM_BARLABEL, NULL, 0, 0);
    for (int i = 0; i < MAP_MODES; i++) mi(NM_ITEM, T(map_names[i]), NULL, 0, CMD_MAPMODE + i);
    mi(NM_TITLE, T("Disasters"), NULL, 0, 0);
    mi(NM_ITEM, T("Fire"), NULL, 0, CMD_FIRE);
    mi(NM_ITEM, T("Flood"), NULL, 0, CMD_FLOOD);
    mi(NM_ITEM, T("Tornado"), NULL, 0, CMD_TORNADO);
    mi(NM_ITEM, T("Earthquake"), NULL, 0, CMD_QUAKE);
    mi(NM_ITEM, T("Monster"), NULL, 0, CMD_MONSTER);
    mi(NM_ITEM, T("Meltdown"), NULL, 0, CMD_MELTDOWN);
    mi(NM_END, NULL, NULL, 0, 0);
    *vi_out = vi;
    if (!vi) return NULL;
    menu = CreateMenusA(newmenu, NULL);
    if (menu && !LayoutMenus(menu, vi, GTMN_NewLookMenus, TRUE, TAG_DONE)) { FreeMenus(menu); menu = NULL; }   /* new look: the menus use the screen's pens (grey, 3D), not the 1.3 black-and-colour 1 look */
    if (menu) {                                               /* every title must be reachable: the last one has to end inside the screen */
        int right = 0; char lb[80];
        for (struct Menu *m = menu; m; m = m->NextMenu) if (m->LeftEdge + m->Width > right) right = m->LeftEdge + m->Width;
        sprintf(lb, "menus: right edge %d of %d pixels", right, (int)scr->Width); logmsg(lb);
    }
    return menu;
}

/* file requester (asl.library); returns 1 and a full path in out, 0 if cancelled */
static int city_imported;                   /* the city came from an original SimCity file and has no .cty name yet */
static char import_file[72];                /* the .cty name the save requester suggests for it */

static void refresh_window_now(struct Window *w);

/* asl message hook: while the file requester is open it shares the message port of the game window, and asl hands us
 * every message that is not its own. Moving the requester uncovers parts of the game window and of the open panels:
 * draw them at once (the main loop waits in AslRequest() meanwhile). Called with A0 = hook, A2 = requester, A1 = message. */
static ULONG asl_msg(register struct Hook *h __asm("a0"), register APTR req __asm("a2"), register struct IntuiMessage *im __asm("a1"))
{
    if (im->Class == IDCMP_REFRESHWINDOW) {
        refresh_window_now(im->IDCMPWindow);
    }
    return 0;
}

static const char *template_error(int r)
{
    switch (r) {
    case TT_READ: return T("The file cannot be read.");
    case TT_NOTILBM: return T("This is not an IFF picture.");
    case TT_SIZE: return T("The picture does not have the size of the template\n(512 pixels wide, 816 high).");
    case TT_FORMAT: return T("The picture cannot be read\n(at most 8 planes, ByteRun1 or not packed).");
    case TT_COLOURS: return T("The tiles use more than 64 colours.");
    case TT_MEMORY: return T("Not enough memory.");
    default: return T("The graphics set could not be saved.");
    }
}

static void switch_tileset(int i);
static void menus_rebuild(void);
/* read the template, add the set to the menu and switch to it */
static int template_in(const char *path, const char *name, const char *out)
{
    BPTR l;
    int r;
    if ((l = Lock((CONST_STRPTR)"PROGDIR:gfx", ACCESS_READ))) UnLock(l);     /* the drawer for the sets, the first time */
    else if ((l = CreateDir((CONST_STRPTR)"PROGDIR:gfx"))) UnLock(l);
    r = tileset_read_template(path, name, out);
    if (r == TT_OK) {
        char f[34];
        const char *fp = (const char *)FilePart((STRPTR)out);
        snprintf(f, sizeof f, "%.*s", (int)strlen(fp) - 4, fp);
        tileset_scan();
        menus_rebuild();
        switch_tileset(tileset_find(f));
        prefs_save();
    }
    return r;
}

/* The tile template (Options > Graphics set > Save tile template): all 960 tiles of the set in use, 16 x 16 pixels each,
 * as an IFF picture 512 pixels wide (32 tiles) to paint on with a 16 x 16 grid; buildings of several tiles put together
 * as on the map, with one free tile between them (the layout: tileset_tpl_layout in tileset.c). Two kinds:
 *  - ECS (ecs = 1): 4 planes, 16 colours, the first 4 those a 16 colour screen keeps (black, grey, white, bar blue), 12
 *    free. A set painted on it is shown on ECS/OCS exactly as painted.
 *  - AGA/RTG: 6 planes, 64 colours, as Extra Half-Brite (32 free, 32 at half brightness) so that it can be painted on any
 *    Amiga too; tiles with only 16 colours (Micropolis) get 16 shades to paint with as 16..31. A painted set with 64 free
 *    colours stays so (no EHB).
 * Tiles and colours are read fresh from the files (the game changes some tiles while it runs). NULL = saved, else the
 * text of the error. */
/* the 4 colours a 16 colour screen keeps for the user interface (build_pal16): black, grey, white, the blue of the bars */
static const UBYTE pal16_fixed[4][3] = { {0x00,0x00,0x00}, {0xaa,0xaa,0xaa}, {0xff,0xff,0xff}, {0x20,0x28,0x50} };
#define PAL_D2(a, b) ((long)((a)[0]-(b)[0])*((a)[0]-(b)[0])*2 + (long)((a)[1]-(b)[1])*((a)[1]-(b)[1])*4 + (long)((a)[2]-(b)[2])*((a)[2]-(b)[2])*3)

/* 16 colours for the ECS template from the 64 of a set (hist: how often each is used): the 4 fixed ones, then 12 free.
 * When the set uses at most 12 other colours they are taken as they are, else the worst represented become centres and
 * move to the mean of their colours (as build_pal16). map[c]: the new number of colour c. */
static void template_pal16(const UBYTE *pal, const long *hist, UBYTE *out, UBYTE *map)
{
    long cen[16][3];
    int cn = 4;
    for (int c = 0; c < 4; c++) for (int k = 0; k < 3; k++) cen[c][k] = pal16_fixed[c][k];
    for (int c = 0; c < 64; c++) {                                    /* the colours used, without the fixed ones and repeats */
        int seen = 0;
        if (!hist[c]) continue;
        for (int j = 0; j < cn && !seen; j++) seen = cen[j][0] == pal[c * 3] && cen[j][1] == pal[c * 3 + 1] && cen[j][2] == pal[c * 3 + 2];
        if (seen) continue;
        if (cn == 16) { cn = 17; break; }                             /* too many: choose */
        for (int k = 0; k < 3; k++) cen[cn][k] = pal[c * 3 + k];
        cn++;
    }
    if (cn > 16) {
        cn = 4;
        while (cn < 16) {                                             /* the worst represented colour (weighted) becomes a centre */
            long best = -1;
            int bi = 0;
            for (int c = 0; c < 64; c++) {
                long d = -1, p0[3] = { pal[c*3], pal[c*3+1], pal[c*3+2] };
                if (!hist[c]) continue;
                for (int j = 0; j < cn; j++) { long e = PAL_D2(p0, cen[j]); if (d < 0 || e < d) d = e; }
                d = (d >> 4) * (hist[c] > 20000 ? 20000 : hist[c]);
                if (d > best) { best = d; bi = c; }
            }
            for (int k = 0; k < 3; k++) cen[cn][k] = pal[bi * 3 + k];
            cn++;
        }
        for (int it = 0; it < 6; it++) {                              /* the 12 free ones to the weighted mean of their colours */
            long sum[16][3], cnt[16];
            memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt);
            for (int c = 0; c < 64; c++) {
                long d = -1, p0[3] = { pal[c*3], pal[c*3+1], pal[c*3+2] };
                int bc = 0;
                if (!hist[c]) continue;
                for (int j = 0; j < 16; j++) { long e = PAL_D2(p0, cen[j]); if (d < 0 || e < d) { d = e; bc = j; } }
                for (int k = 0; k < 3; k++) sum[bc][k] += p0[k] * hist[c];
                cnt[bc] += hist[c];
            }
            for (int j = 4; j < 16; j++) if (cnt[j]) for (int k = 0; k < 3; k++) cen[j][k] = sum[j][k] / cnt[j];
        }
    }
    for (int j = cn; j < 16; j++) for (int k = 0; k < 3; k++) cen[j][k] = 0;   /* unused places: black */
    for (int c = 0; c < 64; c++) {
        long d = -1, p0[3] = { pal[c*3], pal[c*3+1], pal[c*3+2] };
        int bc = 0;
        for (int j = 0; j < (cn > 16 ? 16 : cn); j++) { long e = PAL_D2(p0, cen[j]); if (d < 0 || e < d) { d = e; bc = j; } }
        map[c] = (UBYTE)bc;
    }
    for (int j = 0; j < 16; j++) for (int k = 0; k < 3; k++) out[j * 3 + k] = (UBYTE)cen[j][k];
}

/* colours 16..31 of the AGA/RTG template when the tiles use only 16: shades to paint with (EHB adds them at half
 * brightness as 48..63) */
static const UBYTE template_shades[16][3] = {
    {120,200,80}, {60,160,60}, {170,230,120}, {170,120,70}, {210,170,110}, {120,80,50}, {160,160,160}, {220,220,220},
    {90,150,230}, {160,200,250}, {230,70,50}, {250,160,60}, {250,230,90}, {240,200,160}, {160,100,190}, {60,170,170} };

static const char *save_tile_template(const char *path, int ecs)
{
    UBYTE *t = NULL, *pic = NULL, *pal = NULL, outpal[64 * 3], map[64];
    static UBYTE setpal[256 * 3];
    int depth, base, ncol, maxc = 0;
    long hist[64];
    ULONG camg = ILBM_HIRES | ILBM_LACE;
    const char *err = NULL;
    static UBYTE pos[TILE_COUNT][2];
    int rows = tileset_tpl_layout(pos);
    if (!(pic = AllocVec(512L * rows * 16, MEMF_ANY | MEMF_CLEAR))) return T("Not enough memory.");
    if (tileset_cur >= 0) {                                           /* of a pair: the version the template is for */
        int keep = tileset_prefer16, ok;
        tileset_prefer16 = ecs;
        ok = (t = AllocVec((ULONG)TILE_COUNT * 256, MEMF_ANY)) && tileset_load(tileset_cur, t, setpal, NULL);
        tileset_prefer16 = keep;
        if (!ok) { err = T("The graphics set cannot be read."); goto out; }
        pal = setpal + TS_PEN0 * 3; base = TS_PEN0;
    } else {
        if (!(t = load_file("PROGDIR:res/tiles.bin", NULL)) || !(pal = load_file("PROGDIR:res/palette.bin", NULL))) { err = T("The tiles cannot be read."); goto out; }
        base = 0;
    }
    memset(hist, 0, sizeof hist);
    for (long i = 0; i < (long)TILE_COUNT * 256; i++) {
        int c = t[i] - base;
        if (c < 0 || c > 63) t[i] = (UBYTE)(c = 0); else t[i] = (UBYTE)c;
        hist[c]++;
        if (c > maxc) maxc = c;
    }
    for (int c = 0; c < 64; c++) map[c] = (UBYTE)c;
    if (ecs) {                                                        /* 16 colours: 4 fixed + 12 */
        template_pal16(pal, hist, outpal, map);
        depth = 4; ncol = 16;
    } else {
        int ehb = 1;
        depth = 6; ncol = 64;
        if (maxc < 16) {                                              /* Micropolis or an ECS set: its 16, shades, EHB */
            memcpy(outpal, pal, 16 * 3);
            memcpy(outpal + 16 * 3, template_shades, 16 * 3);
            for (int i = 0; i < 32 * 3; i++) outpal[32 * 3 + i] = (UBYTE)(((outpal[i] >> 4) >> 1) * 17);
        } else memcpy(outpal, pal, 64 * 3);
        for (int i = 0; i < 32 * 3; i++) if (outpal[(32 * 3) + i] != ((outpal[i] >> 4) >> 1) * 17) ehb = 0;
        if (ehb) camg |= ILBM_EHB;                                    /* else 64 free colours (a painted AGA set) */
    }
    for (int n = 0; n < TILE_COUNT; n++)
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) pic[((long)pos[n][1] * 16 + y) * 512 + pos[n][0] * 16 + x] = map[t[(long)n * 256 + y * 16 + x]];
    if (!ilbm_write(path, pic, 512, rows * 16, depth, outpal, ncol, camg)) err = T("The template could not be saved.");
out:
    if (tileset_cur < 0 && pal) FreeVec(pal);
    if (t) FreeVec(t);
    FreeVec(pic);
    return err;
}

static int ask_file(struct Window *win, int save, char *out, size_t n)
{
    int ok = 0;
    static struct Hook msg_hook;
    msg_hook.h_Entry = (ULONG (*)())asl_msg;
    if (!AslBase) return 0;
    if (save && !CityFileName && CityName && *CityName) snprintf(import_file, sizeof import_file, "%.60s.cty", CityName);   /* imported, new or scenario city: its name */
    else import_file[0] = 0;
    /* loading also shows files without a name extension: the cities of the original SimCity ("San Francisco") */
    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)win, ASLFR_TitleText, (ULONG)(save ? T("Save City") : T("Load City")),
        ASLFR_InitialDrawer, (ULONG)"PROGDIR:cities", ASLFR_InitialPattern, (ULONG)(save ? "#?.cty" : "(#?.cty|~(#?.#?))"),
        import_file[0] ? ASLFR_InitialFile : TAG_IGNORE, (ULONG)import_file,
        ASLFR_DoPatterns, TRUE, ASLFR_DoSaveMode, save, ASLFR_RejectIcons, TRUE, ASLFR_IntuiMsgFunc, (ULONG)&msg_hook, TAG_DONE);
    if (fr) {
        if (AslRequest(fr, NULL)) {
            strncpy(out, (char *)fr->fr_Drawer, n - 1); out[n - 1] = 0;
            if (AddPart((STRPTR)out, fr->fr_File, n)) ok = 1;
        }
        FreeAslRequest(fr);
    }
    return ok;
}

/* What is on the screen decides the background sound. Water and built-up area each get their sound when they take up
 * enough of the picture (silent below 15 %, full at 55-60 %); the nature sound fills in whatever neither of them
 * dominates, so open land, forest, a few roads or a thin town all sound like nature. Roads, rails and wires count half
 * as built-up area (a road through the woods is still woods); the middle of the picture counts double. */
#define AMB_MAX 22
static void ambient_update(void)
{
    long water = 0, built = 0, infra = 0, total;
    int sea_dom, city_dom, nat;
    if (!ambient_on || !UserSoundOn || SimMetaSpeed == 0) { ambient_set(0, 0, 0); return; }   /* the speed "Pause" silences it (fades out); a dialog that only holds the simulation does not */
    for (int row = 0; row < VIEW_ROWS; row++) {
        for (int col = 0; col < VIEW_COLS; col++) {
            int mx = view_x + col, my = view_y + row, w, t;
            if (mx < 0 || my < 0 || mx >= WORLD_X || my >= WORLD_Y) continue;
            w = (col > VIEW_COLS / 4 && col < VIEW_COLS * 3 / 4 && row > VIEW_ROWS / 4 && row < VIEW_ROWS * 3 / 4) ? 2 : 1;
            t = (unsigned short)Map[mx][my] & LOMASK;
            if (t >= 2 && t <= 20) water += w;                 /* river, shore, channel */
            else if (t >= 240) built += w;                      /* zones, buildings, plants, stations */
            else if (t >= 64) infra += w;                       /* roads, rails, wires */
            /* everything else (bare land, trees, woods, rubble) is open land: it is what is left over */
        }
    }
    {   long vis = 0;                                           /* all counted tiles, weighted */
        for (int row = 0; row < VIEW_ROWS; row++)
            for (int col = 0; col < VIEW_COLS; col++) {
                int mx = view_x + col, my = view_y + row;
                if (mx < 0 || my < 0 || mx >= WORLD_X || my >= WORLD_Y) continue;
                vis += (col > VIEW_COLS / 4 && col < VIEW_COLS * 3 / 4 && row > VIEW_ROWS / 4 && row < VIEW_ROWS * 3 / 4) ? 2 : 1;
            }
        total = vis ? vis : 1;
    }
    {   long ws = water * 100 / total, cs = (built * 100 + infra * 50) / total;      /* shares in percent */
        long sd = (ws - 15) * 100 / 40, cd = (cs - 15) * 100 / 45;                  /* how strongly each one dominates, 0..100 */
        sea_dom = (int)(sd < 0 ? 0 : sd > 100 ? 100 : sd);
        city_dom = (int)(cd < 0 ? 0 : cd > 100 ? 100 : cd);
    }
    nat = 100 - (sea_dom > city_dom ? sea_dom : city_dom);                          /* nature fills in what neither dominates */
    {   int mx = AMB_MAX * 2 * sound_amb_vol / 100;                 /* slider 50 % = the old default level */
        ambient_set(sea_dom * mx / 100, city_dom * mx / 100, nat * mx / 100);
    }
    if (debug_log) { static int last[3] = { -1, -1, -1 }; if (last[0] != sea_dom || last[1] != city_dom || last[2] != nat) {
        char b[96]; sprintf(b, "ambient: sea %d city %d nature %d (water %ld%%, built %ld%%, infra %ld%%)", sea_dom, city_dom, nat, water * 100 / total, built * 100 / total, infra * 100 / total);
        logmsg(b); last[0] = sea_dom; last[1] = city_dom; last[2] = nat; } }
}

static void recenter(void)
{
    view_x = WORLD_X / 2 - VIEW_COLS / 2;
    view_y = WORLD_Y / 2 - VIEW_ROWS / 2;
}

void UpdateHeads();                         /* w_update.c: the core sends date, funds and demand again */
static int title_now;                       /* the screen title bar is due in this pass, not only every 8th */
static long load_pop = -1;                  /* population right after loading, shown until the first evaluation */

/* a city was loaded, generated or imported: show its name, date, funds and population at once. The core would send date
 * and funds only with the next simulation step (never while the game is paused) and the population only with the first
 * evaluation (on "slow" about 16 seconds later). */
/* ---- graphics sets (tileset.c) ---- */
static int apply_tileset(int idx)                          /* idx -1 = the Micropolis tiles; returns the index in use */
{
    if (set_objects) { FreeVec(set_objects); set_objects = NULL; }
    if (idx >= 0 && tiles && tileset_load(idx, tiles, palette, &set_objects)) { map_from_tiles(tiles); tileset_on = 1; tileset_cur = idx; set_ecs = tileset_loaded_ecs(); return idx; }
    if (tileset_on) {                                      /* back to res/tiles.bin and res/tilessm.bin */
        BPTR f = Open((CONST_STRPTR)"PROGDIR:res/tiles.bin", MODE_OLDFILE);
        if (f) { Read(f, tiles, 960L * 256); Close(f); }
        map_free(); map_load();
    }
    tileset_on = 0; tileset_cur = -1;
    return -1;
}

static void switch_tileset(int idx)                        /* while the game runs: tiles, colours, atlas, everything drawn again */
{
    char b[80];
    apply_tileset(idx);
    if (planar16) build_pal16();                           /* 16 colours: chosen again for the new tiles */
    if (g_scr) screen_palette(g_scr);
    if (atlas && g_scr) { WaitBlit(); FreeBitMap(atlas); atlas = NULL; if (!atlas_make(g_scr)) logmsg("graphics set: no atlas"); }
    snprintf(pref_tileset, sizeof pref_tileset, "%s", tileset_cur >= 0 ? tileset_file(tileset_cur) : "");
    full_redraw = 1; first_present = 1; toolbar_dirty = status_dirty = demand_dirty = 1; tb_label_only = 0; last_line1[0] = 0;
    map_dirty = 1; map_panel_dirty = 1;
    for (int i = 0; i < NPANELS; i++) if (panels[i].dirty) *panels[i].dirty = 1;
    snprintf(b, sizeof b, "graphics set: %s", tileset_cur >= 0 ? tileset_name(tileset_cur) : "Micropolis"); logmsg(b);
}

/* is a disk of this name in a drive? (looks in the list of volumes: no "Please insert volume" requester) */
static int volume_present(const char *name)
{
    struct DosList *dl = LockDosList(LDF_VOLUMES | LDF_READ);
    int found = FindDosEntry(dl, (CONST_STRPTR)name, LDF_VOLUMES) != NULL;
    UnLockDosList(LDF_VOLUMES | LDF_READ);
    return found;
}

static int ask_any_file(struct Window *win, int save, const char *title, const char *drawer, const char *file, char *out, size_t n)   /* 1 = a file was chosen; file: the name filled in */
{
    int ok = 0;
    static struct Hook msg_hook;
    msg_hook.h_Entry = (ULONG (*)())asl_msg;
    if (!AslBase) return 0;
    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Window, (ULONG)win, ASLFR_TitleText, (ULONG)title,
        ASLFR_InitialDrawer, (ULONG)drawer, ASLFR_InitialFile, (ULONG)(file ? file : ""), ASLFR_DoSaveMode, save, ASLFR_RejectIcons, TRUE, ASLFR_IntuiMsgFunc, (ULONG)&msg_hook, TAG_DONE);
    if (fr) {
        if (AslRequest(fr, NULL)) {
            strncpy(out, (char *)fr->fr_Drawer, n - 1); out[n - 1] = 0;
            if (fr->fr_File[0] && AddPart((STRPTR)out, fr->fr_File, n)) ok = 1;
        }
        FreeAslRequest(fr);
    }
    return ok;
}

static void after_load(void);
static void load_city_file(char *path)                  /* "Load City" after the file requester (and the test option load=) */
{
    int r = city_load_any(path);
    if (r != CITY_FAILED) {
        undo_clear(); EraseOverlay(); recenter(); after_load(); speed_from_file(); clean_time = (long)CityTime; tool_used = 0; city_imported = r == CITY_IMPORTED;
        if (city_imported) snprintf(status_msg, sizeof status_msg, T("Imported %s from the original SimCity"), CityName ? CityName : path);
        else snprintf(status_msg, sizeof status_msg, T("Loaded %s"), path);
    }
    else snprintf(status_msg, sizeof status_msg, T("Could not load %s"), path);
}

static void after_load(void)
{
    UpdateHeads();
    load_pop = ((long)ResPop + ComPop * 8L + IndPop * 8L) * 20L;   /* the census is complete now; the first simulation steps count again from 0 */
    title_now = 1; dirty = 1;
}

/* ---------- About box: version, build, machine - to tell which variant is running ---------- */
static int scr_depth_shown, scr_mode_shown;       /* filled in at startup */

static void show_about(void)
{
    char txt[800], cpu[40] = "68000", fpu[24] = "", modeline[60], snd[60];
    sound_status(snd);
    if (!UserSoundOn) strcpy(snd, T("Sound: switched off (Options menu)"));
    sprintf(modeline, T("Screen 0x%08lx, %dx%d, %d bit"), (unsigned long)scr_mode_shown, scr_w, scr_h, scr_depth_shown);
    UWORD af = SysBase->AttnFlags;
    strcpy(fpu, T("no FPU"));
    if (af & AFF_68010) strcpy(cpu, "68010");
    if (af & AFF_68020) strcpy(cpu, "68020");
    if (af & AFF_68030) strcpy(cpu, "68030");
    if (af & AFF_68040) strcpy(cpu, "68040");
    if (af & 0x80) strcpy(cpu, "68060");                 /* AFF_68060 */
    if (af & (AFF_68881 | AFF_68882)) strcpy(fpu, (af & AFF_68882) ? "68882" : "68881");
    if (af & AFF_FPU40) strcpy(fpu, "FPU");
    {   char *q = txt;
        q += sprintf(q, "%s\n", T("Micropolis for AmigaOS 3"));
        q += sprintf(q, T("Version %s (%s)"), VERSION, VER_DATE); *q++ = '\n';
        q += sprintf(q, T("Build  %s  %s"), BUILD_TIME, BUILD_REV); *q++ = '\n';      /* no blank line: the box holds 15 lines and the credits need 2-3 */
        q += sprintf(q, T("CPU %s, %s"), cpu, fpu); *q++ = '\n';
        q += sprintf(q, "%s\n", modeline);
        q += sprintf(q, T("Memory: %ld KB Chip, %ld KB Fast free"), (long)(AvailMem(MEMF_CHIP) / 1024), (long)(AvailMem(MEMF_FAST) / 1024)); *q++ = '\n';
        q += sprintf(q, "%s\n\n", snd);
        q += sprintf(q, "%s\n", T("Simulation and graphics from Micropolis, the open-source SimCity (GPL v3, (c) Electronic Arts)."));
        q += sprintf(q, T("Original design Will Wright, Unix version Don Hopkins, Amiga version %s."), "J\366rg M\374ller & Thomas S\374\337"); *q++ = '\n';   /* names in Latin-1, the 8x8 font has these letters */
        q += sprintf(q, "%s", T("Translations: see the catalogs in the Catalogs drawer."));
    }
    notice_show_text(T("About Micropolis"), txt);
    notice_dirty = 1;
}

/* returns 0 to quit */
static void fail(const char *fmt, ...);
static void guide_poll(void)                                 /* AmigaGuide talks to us through messages */
{
    struct AmigaGuideMsg *gm;
    if (!guide_handle) return;
    while ((gm = GetAmigaGuideMsg(guide_handle))) {
        if (gm->agm_Type == ToolStatusID && gm->agm_Pri_Ret) { char lb[60]; sprintf(lb, "help: error %ld", (long)gm->agm_Pri_Ret); logmsg(lb); }
        ReplyAmigaGuideMsg(gm);
    }
}

static void show_help(void)                                  /* AmigaGuide document next to the program */
{
    struct NewAmigaGuide nag;
    if (!AmigaGuideBase) { fail(T("amigaguide.library is not available.")); return; }
    if (guide_handle) { CloseAmigaGuide(guide_handle); guide_handle = NULL; }
    memset(&nag, 0, sizeof nag);
    {   BPTR pd = GetProgramDir();                          /* the guide's process does not know our PROGDIR: */
        if (pd && NameFromLock(pd, (STRPTR)guide_path, sizeof guide_path - 20) && AddPart((STRPTR)guide_path, (STRPTR)"Micropolis.guide", sizeof guide_path)) ;
        else strcpy(guide_path, "PROGDIR:Micropolis.guide");
    }
    {   char loc[240];                                      /* a translated guide lives next to the catalog: Catalogs/<language>/Micropolis.guide */
        BPTR l;
        strcpy(loc, guide_path);
        char *sl = strrchr(loc, '/'); if (!sl) sl = strrchr(loc, ':');
        if (sl && strcmp(l10n_language(), "english")) {
            sprintf(sl + 1, "Catalogs/%s/Micropolis.guide", l10n_language());
            if ((l = Lock((CONST_STRPTR)loc, ACCESS_READ))) { UnLock(l); strcpy(guide_path, loc); }
        }
    }
    nag.nag_Name = (STRPTR)guide_path;
    nag.nag_Screen = g_scr;
    nag.nag_BaseName = (STRPTR)"Micropolis";
    guide_handle = OpenAmigaGuideA(&nag, NULL);
    { char lb[300]; sprintf(lb, "help: path=%s scr=%p err=%ld", guide_path, (void *)g_scr, (long)IoErr()); logmsg(lb); }
    logmsg(guide_handle ? "help: guide opened" : "help: guide open failed");
    if (!guide_handle) fail(T("Cannot open Micropolis.guide."));
}

static void save_city(struct Window *win, const char *path)
{
    char name[256];
    strncpy(name, path, sizeof name - 1); name[sizeof name - 1] = 0;     /* SaveCityAs takes ownership of its own copy and cuts the name it is given */
    save_state = 0;
    speed_to_file();
    SaveCityAs(name);
    if (save_state == 1) { sprintf(status_msg, T("Saved %s"), path); clean_time = (long)CityTime; tool_used = 0; }
    else {
        sprintf(status_msg, T("Could not save %s"), path);
        fail(T("Cannot save the city:\n%s"), save_state == 2 ? save_msg : T("unknown error"));
    }
}

static int menu_speed = -1;                                   /* the speed the check marks of the Speed menu show */
static void menu_sync(void)                                  /* make the check marks of the menu match the game's variables (after loading a city) */
{
    struct Window *w[1 + NPANELS]; int n = 0;
    if (!g_menu) return;
    if (main_window_ptr) w[n++] = main_window_ptr;
    for (int i = 0; i < NPANELS; i++) if (panels[i].win) w[n++] = panels[i].win;
    for (int i = 0; i < n; i++) ClearMenuStrip(w[i]);
    for (struct Menu *m = g_menu; m; m = m->NextMenu)
        for (struct MenuItem *top = m->FirstItem; top; top = top->NextItem)
         for (struct MenuItem *it = top; it; it = (it == top) ? top->SubItem : it->NextItem) {
            int id = (int)(long)GTMENUITEM_USERDATA(it), want = -1;
            switch (id) {
            case CMD_AUTOBULLDOZE: want = autoBulldoze; break;
            case CMD_AUTOBUDGET: want = autoBudget; break;
            case CMD_DISASTERS: want = !NoDisasters; break;
            case CMD_SOUND: want = UserSoundOn; break;
            case CMD_AUTOGO: want = autoGo; break;
            case CMD_ANIM: want = DoAnimation; break;
            case CMD_WORLDANIM: want = world_anim; break;
            case CMD_MSGS: want = DoMessages; break;
            case CMD_NOTICES: want = DoNotices; break;
            case CMD_PAUSE: want = speed_level() == 0; break;
            case CMD_TURTLE: want = speed_level() == 1; break;
            case CMD_SLOW: case CMD_MEDIUM: case CMD_FAST: want = speed_level() == id - CMD_SLOW + 2; break;
            default:
                if (id >= CMD_LEVEL && id < CMD_LEVEL + 3) want = (GameLevel == id - CMD_LEVEL);
            }
            if (want >= 0) { if (want) it->Flags |= CHECKED; else it->Flags &= ~CHECKED; }
        }
    for (int i = 0; i < n; i++) ResetMenuStrip(w[i], g_menu);
}

static int easy(struct Window *win, const char *text, const char *gadgets);
static int ask_quit(struct Window *win);

static APTR menu_vi;                                        /* the visual info of a menu strip made again (the first one is main's) */
static int menus_gen;                                       /* counts menus_rebuild(): a menu loop must not go on in a freed strip */
static void menus_rebuild(void)                             /* a new menu strip, e.g. after new graphics sets were imported */
{
    struct Window *w[1 + NPANELS]; int n = 0;
    APTR nvi = NULL;
    struct Menu *m;
    if (!g_menu || !g_scr) return;
    m = make_menus(g_scr, &nvi);
    if (!m) { if (nvi) FreeVisualInfo(nvi); return; }
    if (main_window_ptr) w[n++] = main_window_ptr;
    for (int i = 0; i < NPANELS; i++) if (panels[i].win) w[n++] = panels[i].win;
    for (int i = 0; i < n; i++) ClearMenuStrip(w[i]);
    FreeMenus(g_menu); g_menu = m; menus_gen++;
    if (menu_vi) FreeVisualInfo(menu_vi);
    menu_vi = nvi;
    for (int i = 0; i < n; i++) SetMenuStrip(w[i], g_menu);
}

static void set_busy(struct Window *w, int on)
{
    if (w && IntuitionBase->LibNode.lib_Version >= 39) SetWindowPointer(w, WA_BusyPointer, on, TAG_DONE);
}
static int new_city_dialog(struct Window *win);
static int scenario_window(struct Window *win);
static int dbg_del_yes, dbg_del_pick;       /* test option delset=FILE: pick that set in the list and delete it without asking */
static int delset_window(struct Window *win);
static int dbg_budget_test;                     /* test option budgettest: the window takes a picture and answers Continue */
static void budget_window(struct Window *win);
static int dbg_settings_out = -1;
static void settings_live(void *p)              /* the settings window is open: sound switches, volumes and the output act at once (Cancel restores them) */
{
    struct settings *v = p;
    if (dbg_settings_out >= 0) { v->output = dbg_settings_out; dbg_settings_out = -1; }   /* test settingslive=N,out: as if that output was chosen */
    if (v->output != sound_output) { sound_set_output(v->output); v->output = sound_output; }   /* an AHI unit that cannot be opened: the system sound */
    UserSoundOn = v->on[ST_SOUND]; ambient_on = v->on[ST_AMBIENT];
    sound_fx_vol = v->fxvol; sound_amb_vol = v->ambvol;
    ambient_update();
    ambient_tick(); ambient_tick(); ambient_tick();       /* 10 calls a second instead of one per frame: fade at about the usual speed */
}

static int settings_window(struct Window *win);
static int do_command(int id, struct Window *win, struct MenuItem *item)
{
    char path[256];
    int checked = item && (item->Flags & CHECKED);
    if (id >= CMD_MAPMODE && id < CMD_MAPMODE + MAP_MODES) {
        map_mode = id - CMD_MAPMODE; map_visible = 1; map_dirty = 1; map_panel_dirty = 1;
        sprintf(status_msg, T("Map: %s"), T(map_names[map_mode]));
        return 1;
    }
    if (id > CMD_SCEN && id <= CMD_SCEN + 8) {            /* scenario: load it and show its story, as the original does */
        undo_clear(); EraseOverlay(); LoadScenario((short)(id - CMD_SCEN)); clean_time = (long)CityTime; tool_used = 0; city_imported = 0;
        recenter(); after_load();
        notice_show(id - CMD_SCEN); notice_dirty = 1;
        return 1;
    }
    if (id >= CMD_LANG && id < CMD_LANG + 4) {              /* language: used from the next start */
        static const char *const code[4] = { "", "english", "deutsch", "polski" };
        strcpy(pref_lang, code[id - CMD_LANG]);
        prefs_save();
        easy(win, T("The language changes at the next start of Micropolis."), T("OK"));
        return 1;
    }
    if (id >= CMD_TILESET && id <= CMD_TILESET + TS_MAX) {   /* graphics set: at once */
        switch_tileset(id - CMD_TILESET - 1);
        prefs_save();
        snprintf(status_msg, sizeof status_msg, T("Graphics set: %s"), tileset_cur >= 0 ? tileset_name(tileset_cur) : "Micropolis");
        return 1;
    }
    if (id == CMD_IMPORTSET) {
        static char msg[300];
        int n;
        const char *disk = volume_present("Ancient Cities") ? "Ancient Cities:" : volume_present("Future Cities") ? "Future Cities:" : "DF0:";
        if (!ask_any_file(win, 0, T("SimCity graphics disk: any file (e.g. file1.dat)"), disk, "file1.dat", path, sizeof path)) return 1;
        full_redraw = 1; first_present = 1; toolbar_dirty = status_dirty = demand_dirty = 1; tb_label_only = 0; last_line1[0] = 0;
        render_frame(win);                                    /* the map where the requester was, before the import takes its seconds */
        set_busy(win, 1);
        n = tileset_import(path, msg, sizeof msg);
        set_busy(win, 0);
        tileset_scan();
        menus_rebuild();
        if (n) {
            char t[600];
            snprintf(t, sizeof t, T("Imported %d graphics sets:\n%s\n\nChoose one in Options > Graphics set."), n, msg);
            if (tileset_count() < 7)                          /* the sets of the other disk are missing */
                snprintf(t + strlen(t), sizeof t - strlen(t), "\n\n%s", T("The other disk (\"Ancient Cities\" or \"Future Cities\")\nhas three more sets: import it the same way."));
            easy(win, t, T("OK"));
        }
        else easy(win, T("No graphics set was found next to this file.\nChoose a file on the disk \"SimCity Graphics Set\"\n(e.g. file1.dat)."), T("OK"));
        return 1;
    }
    if (id == CMD_TEMPLATE || id == CMD_TEMPLATE16) {    /* the tiles of the set in use as an IFF picture to paint on */
        char file[48];
        const char *err;
        int ecs = id == CMD_TEMPLATE16;
        snprintf(file, sizeof file, "%s%s_tiles.iff", tileset_cur >= 0 ? tileset_file(tileset_cur) : "Micropolis", ecs ? "_ecs" : "");
        if (!ask_any_file(win, 1, T("Save tile template"), "PROGDIR:", file, path, sizeof path)) return 1;
        set_busy(win, 1);
        err = save_tile_template(path, ecs);
        set_busy(win, 0);
        if (err) easy(win, err, T("OK"));
        else snprintf(status_msg, sizeof status_msg, T("Template saved: %s"), FilePart((STRPTR)path));
        return 1;
    }
    if (id == CMD_DELSET && tileset_count() > 0) {        /* a set from the list (not Micropolis): its file(s) in PROGDIR:gfx, after asking */
        char name[40], t[300], keep[40];
        int i = delset_window(win), n;
        if (i < 0) return 1;
        snprintf(name, sizeof name, "%s", tileset_name(i));
        snprintf(t, sizeof t, tileset_is_pair(i) ? T("Delete the graphics set \"%s\"\n(its ECS and its AGA/RTG version)?\nThis cannot be undone.")
                                                 : T("Delete the graphics set \"%s\"?\nThis cannot be undone."), name);
        if (!dbg_del_yes && easy(win, t, T("Delete|Cancel")) != 1) return 1;
        if (i == tileset_cur) switch_tileset(-1);         /* the set in use: Micropolis first (the set is in memory, its index goes away) */
        snprintf(keep, sizeof keep, "%s", tileset_cur >= 0 ? tileset_file(tileset_cur) : "");
        n = tileset_delete(i);
        tileset_scan();
        if (tileset_cur >= 0) tileset_cur = tileset_find(keep);   /* the set in use keeps going, its index may have changed */
        menus_rebuild();
        prefs_save();
        if (n) snprintf(status_msg, sizeof status_msg, T("Graphics set deleted: %s"), name);
        else snprintf(status_msg, sizeof status_msg, T("Could not delete the graphics set %s"), name);
        return 1;
    }
    if (id == CMD_TEMPLATE_IN) {                          /* a painted template -> a graphics set with 16 x 16 tiles */
        char name[40], out[80], t[300];
        BPTR l;
        int r;
        if (!ask_any_file(win, 0, T("Read painted template"), "PROGDIR:", NULL, path, sizeof path)) return 1;
        tileset_template_target(path, name, sizeof name, out, sizeof out);
        if ((l = Lock((CONST_STRPTR)out, ACCESS_READ))) {
            UnLock(l);
            snprintf(t, sizeof t, T("A graphics set \"%s\" exists already.\nReplace it?"), name);
            if (easy(win, t, T("Replace|Cancel")) != 1) return 1;
        }
        set_busy(win, 1);
        r = template_in(path, name, out);
        set_busy(win, 0);
        if (r != TT_OK) { easy(win, template_error(r), T("OK")); return 1; }
        snprintf(status_msg, sizeof status_msg, T("Graphics set: %s"), name);
        return 1;
    }
    if (id >= CMD_LEVEL && id < CMD_LEVEL + 3) {          /* difficulty: the start funds of the next new city, and the evaluation */
        pref_level = id - CMD_LEVEL;
        SetGameLevel((short)pref_level);
        prefs_save();
        sprintf(status_msg, T("Level: %s"), pref_level == 0 ? T("Easy") : pref_level == 1 ? T("Medium") : T("Hard"));
        return 1;
    }
    switch (id) {
    case CMD_HELP: show_help(); break;
    case CMD_ABOUT: show_about(); break;
    case CMD_UNDO: case CMD_REDO: {
        int n = id == CMD_UNDO ? undo_undo() : undo_redo();
        if (n < 0) sprintf(status_msg, id == CMD_UNDO ? T("Nothing to undo") : T("Nothing to redo"));
        else { sprintf(status_msg, id == CMD_UNDO ? T("Undone: %d tiles") : T("Redone: %d tiles"), n); tool_used = 1; full_redraw = 1; map_dirty = 1; }
        break;
    }
    case CMD_NEW: new_city_dialog(win); break;
    case CMD_PLAYSCEN: { int sc = scenario_window(win); if (sc > 0) return do_command(CMD_SCEN + sc, win, NULL); break; }
    case CMD_LOAD:
        if (ask_file(win, 0, path, sizeof path)) load_city_file(path);
        break;
    case CMD_SAVE:
        if (CityFileName) { strncpy(path, CityFileName, sizeof path - 1); path[sizeof path - 1] = 0; save_city(win, path); break; }
        /* no name yet: fall through to "Save As" */
    case CMD_SAVEAS:
        if (ask_file(win, 1, path, sizeof path)) {
            size_t l = strlen(path);
            if (l < 4 || strcasecmp(path + l - 4, ".cty")) strncat(path, ".cty", sizeof path - l - 1);   /* the file requester's pattern is #?.cty */
            save_city(win, path);
        }
        break;
    case CMD_QUIT: return ask_quit(win) ? 0 : 1;
    case CMD_PAUSE: set_level(0); break;
    case CMD_TURTLE: set_level(1); break;
    case CMD_SLOW: set_level(2); break;
    case CMD_MEDIUM: set_level(3); break;
    case CMD_FAST: set_level(4); break;
    case CMD_AUTOBULLDOZE: autoBulldoze = checked; break;
    case CMD_AUTOBUDGET: autoBudget = checked; break;
    case CMD_DISASTERS: NoDisasters = !checked; break;
    case CMD_SOUND: UserSoundOn = checked; break;
    case CMD_AUTOGO: autoGo = checked; MustUpdateOptions = 1; break;
    case CMD_ANIM: DoAnimation = checked; MustUpdateOptions = 1; full_redraw = 1; break;
    case CMD_WORLDANIM: world_anim = checked; full_redraw = 1; break;
    case CMD_MSGS: DoMessages = checked; MustUpdateOptions = 1; break;
    case CMD_AMBIENT: ambient_on = checked; break;
    case CMD_CLASSIC: classic_icons = checked; toolbar_dirty = 1; tb_label_only = 0; break;
    case CMD_SETICONS: set_icons = checked; toolbar_dirty = 1; tb_label_only = 0; break;
    case CMD_STARTMENU: start_menu = checked; break;
    case CMD_SPEAK: speak_tools = checked; break;
    case CMD_NOTICES: DoNotices = checked; MustUpdateOptions = 1; break;
    case CMD_OVERLAY: map_mode = (map_mode + 1) % MAP_MODES; map_visible = 1; map_dirty = 1; map_panel_dirty = 1; sprintf(status_msg, T("Map: %s"), T(map_names[map_mode])); break;
    case CMD_ASKMODE:
        pref_ask = checked;
        if (!pref_ask) { pref_mode = (ULONG)scr_mode_shown; pref_w = scr_w; pref_h = scr_h; pref_depth = scr_depth_shown; }   /* keep using the current mode */
        prefs_save();
        sprintf(status_msg, pref_ask ? T("The screen mode will be asked at the next start.") : T("This screen mode is used from now on."));
        break;
    case CMD_BUDGET: DoBudgetFromMenu(); break;
    case CMD_SETTINGS: settings_window(win); break;
    case CMD_EVAL: open_info_panel(P_EVAL); break;
    case CMD_GRAPHS: open_info_panel(P_GRAPH); break;
    case CMD_MAP: map_visible = !map_visible; map_dirty = 1; break;
    case CMD_FIRE: MakeFire(); break;
    case CMD_FLOOD: MakeFlood(); break;
    case CMD_TORNADO: MakeTornado(); break;
    case CMD_QUAKE: MakeEarthquake(); break;
    case CMD_MONSTER: MakeMonster(); break;
    case CMD_MELTDOWN: MakeMeltdown(); break;
    }
    return 1;
}


static int easy_centered;                                  /* the start menu: centred, just below the status bar */

static void repaint_now(struct Window *win)                /* draw the damaged parts of the game window at once, while the main loop waits for a requester */
{
    BeginRefresh(win);
    full_redraw = 1; first_present = 1; toolbar_dirty = status_dirty = demand_dirty = 1; tb_label_only = 0; last_line1[0] = 0;
    render_frame(win);
    EndRefresh(win, TRUE);
    full_redraw = 1; first_present = 1; toolbar_dirty = status_dirty = demand_dirty = 1; last_line1[0] = 0;   /* and once more in full afterwards */
}

static void refresh_window_now(struct Window *w)           /* an uncovered game window or panel, while a requester waits */
{
    if (w == main_window_ptr) { repaint_now(w); return; }
    for (int i = 0; i < NPANELS; i++) if (panels[i].win == w) { BeginRefresh(w); panel_render(i); EndRefresh(w, TRUE); return; }
}

static void refresh_pending(void)                          /* take only the refresh messages from the shared port; the rest stays for the main loop */
{
    struct Window *todo[1 + NPANELS]; int n = 0;
    struct Node *nd, *nx;
    if (!idcmp_port) return;
    Forbid();
    for (nd = idcmp_port->mp_MsgList.lh_Head; (nx = nd->ln_Succ); nd = nx) {
        struct IntuiMessage *m = (struct IntuiMessage *)nd;
        if (m->Class != IDCMP_REFRESHWINDOW) continue;
        Remove(nd);
        if (n < 1 + NPANELS) { int k; for (k = 0; k < n && todo[k] != m->IDCMPWindow; k++) ; if (k == n) todo[n++] = m->IDCMPWindow; }
        ReplyMsg((struct Message *)m);
    }
    Permit();
    for (int i = 0; i < n; i++) refresh_window_now(todo[i]);
}

static int easy(struct Window *win, const char *text, const char *gadgets)   /* 1..n for the buttons left to right, the last = 0 */
{
    struct EasyStruct es;
    struct Window *rw;
    LONG r;
    es.es_StructSize = sizeof(struct EasyStruct); es.es_Flags = 0;
    es.es_Title = (CONST_STRPTR)"Micropolis"; es.es_TextFormat = (CONST_STRPTR)text; es.es_GadgetFormat = (CONST_STRPTR)gadgets;
    if (!win || !idcmp_port) return (int)EasyRequestArgs(win, &es, NULL, NULL);
    rw = BuildEasyRequestArgs(win, &es, 0, NULL);             /* like EasyRequest, but we wait ourselves: the game windows are drawn again when the requester is moved */
    if ((ULONG)rw <= 1) return (int)(ULONG)rw;
    if (easy_centered) {                                       /* Intuition opens it at the top left: move it */
        struct Screen *s = rw->WScreen;
        int x = (s->Width - rw->Width) / 2, y = win->TopEdge + BAR_H + 6;
        if (y + rw->Height > s->Height) y = s->Height - rw->Height;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        MoveWindow(rw, x - rw->LeftEdge, y - rw->TopEdge);
        for (int i = 0; i < 50 && (rw->LeftEdge != x || rw->TopEdge != y); i++) Delay(1);   /* Intuition moves it a moment later */
        {   char b[120]; sprintf(b, "requester %dx%d at %d,%d (screen %dx%d, status bar from y %d)", rw->Width, rw->Height, rw->LeftEdge, rw->TopEdge, s->Width, s->Height, win->TopEdge); logmsg(b); }
        refresh_window_now(win); }                             /* where the requester first opened */
    {   ULONG sigs = (1UL << rw->UserPort->mp_SigBit) | (1UL << idcmp_port->mp_SigBit);
        while ((r = SysReqHandler(rw, NULL, FALSE)) == -2) {
            refresh_pending();
            Wait(sigs);
        } }
    FreeSysRequest(rw);
    refresh_pending();
    refresh_window_now(win);                                   /* where it stood: the next requester (file, scenario) may open at once */
    return (int)r;
}

/* ---- New City ---- */
static char city_name_buf[NC_NAME_LEN];                    /* CityName points here after a new city (the core keeps the pointer) */

static void new_city_now(int seed)                         /* seed -1: a random map; the terrain globals must be set */
{
    city_imported = 0;
    undo_clear(); EraseOverlay();
    if (seed < 0) GenerateNewCity(); else GenerateSomeCity(seed);
    CityTax = 7; SetGameLevelFunds((short)pref_level); setSpeed(2); clean_time = (long)CityTime; tool_used = 0; recenter(); after_load();
    menu_sync_pending = 1;
    sprintf(status_msg, T("New city generated."));
}

static void nc_blit(UBYTE *buf, int stride, struct RastPort *rp, int dx, int dy, int w, int h) { blit_buf(buf, stride, 0, 0, rp, dx, dy, w, h); }

static void screen_shot(const char *what)                  /* test support: the screen as pens + palette, next to the dump file (palette screens only) */
{
    char path[160]; FILE *f; struct Screen *s = g_scr;
    static ULONG rgb[256 * 3 + 2];
    if (!dbg_dump[0] || !s) return;
    snprintf(path, sizeof path, "%s.%s", dbg_dump, what);
    if (!(f = fopen(path, "wb"))) return;
    UWORD hdr[4] = { 0x5353, (UWORD)s->Width, (UWORD)s->Height, 0 };
    fwrite(hdr, 2, 4, f);
    for (int y = 0; y < s->Height; y++) {
        static UBYTE row[MAX_W + 64];
        int w = s->Width < (int)sizeof row ? s->Width : (int)sizeof row;
        for (int x = 0; x < w; x++) row[x] = (UBYTE)ReadPixel(&s->RastPort, x, y);
        fwrite(row, 1, (size_t)w, f);
    }
    GetRGB32(s->ViewPort.ColorMap, 0, 256, rgb);
    for (int i = 0; i < 256 * 3; i++) fputc((int)(rgb[i] >> 24), f);
    fclose(f);
    logmsg(path);
}

static int pick_scenario(struct Window *win);
static int dbg_scen_test;                   /* test option scentest: the scenario window takes a screen picture and closes */
/* the "Play scenario" window (newcity_ui.c): 1..8, 0 = cancelled; without GadTools or when it cannot open: the old requesters */
static int scenario_window(struct Window *win)
{
    struct newcity_hooks h;
    struct Requester blk;
    int r, blocked;
    if (!GadToolsBase || !idcmp_port) return pick_scenario(win);
    memset(&h, 0, sizeof h);
    h.refresh = refresh_pending; h.shared_sigs = 1UL << idcmp_port->mp_SigBit; h.blit = nc_blit;
    h.test_shot = dbg_scen_test ? screen_shot : NULL;
    InitRequester(&blk);
    blocked = Request(&blk, win);                          /* no clicks into the game while the window is open */
    r = scenario_dialog(win, &h);
    if (blocked) EndRequest(&blk, win);
    refresh_pending();
    return r < 0 ? pick_scenario(win) : r;
}

/* the settings window (Options > Settings..., newcity_ui.c): the values of now in, what changed is applied through
 * do_command as the menu items did it before (with a menu item made up for the check mark) */
static int dbg_settings_test;               /* test option settingstest: the window takes a screen picture and answers OK */
static int settings_window(struct Window *win)
{
    static const char *const code[4] = { "", "english", "deutsch", "polski" };
    static const int cmd[ST_N] = { CMD_AUTOBULLDOZE, CMD_AUTOBUDGET, CMD_DISASTERS, CMD_MSGS, CMD_NOTICES, CMD_AUTOGO, CMD_STARTMENU,
                                   CMD_ASKMODE, CMD_SETICONS, CMD_CLASSIC, CMD_ANIM, CMD_WORLDANIM, CMD_SOUND, CMD_AMBIENT, CMD_SPEAK };
    static char outl[5][48];
    const char *lang[5], *sets[TS_MAX + 2], *outs[6];
    struct settings st, old;
    struct newcity_hooks h;
    struct Requester blk;
    int r, blocked, n = 1 + tileset_count();
    if (!GadToolsBase || !idcmp_port) return 0;
    lang[0] = T("Automatic (system setting)"); lang[1] = "English"; lang[2] = "Deutsch"; lang[3] = "Polski"; lang[4] = NULL;
    sets[0] = "Micropolis";
    for (int i = 1; i < n && i < TS_MAX + 1; i++) sets[i] = tileset_name(i - 1);
    sets[n < TS_MAX + 1 ? n : TS_MAX + 1] = NULL;
    strcpy(outl[0], T("Output: system (Paula)"));
    for (int i = 1; i < 5; i++) sprintf(outl[i], T("Output: AHI unit %d"), i - 1);
    for (int i = 0; i < 5; i++) outs[i] = outl[i];
    outs[5] = NULL;
    memset(&st, 0, sizeof st);
    st.on[ST_BULLDOZE] = autoBulldoze != 0; st.on[ST_BUDGET] = autoBudget != 0; st.on[ST_DISASTERS] = !NoDisasters;
    st.on[ST_MSGS] = DoMessages != 0; st.on[ST_NOTICES] = DoNotices != 0; st.on[ST_AUTOGO] = autoGo != 0;
    st.on[ST_STARTMENU] = start_menu != 0; st.on[ST_ASKMODE] = pref_ask != 0; st.on[ST_SETICONS] = set_icons != 0;
    st.on[ST_CLASSIC] = classic_icons != 0; st.on[ST_ANIM] = DoAnimation != 0; st.on[ST_WORLD] = world_anim != 0;
    st.on[ST_SOUND] = UserSoundOn != 0; st.on[ST_AMBIENT] = ambient_on != 0; st.on[ST_SPEAK] = speak_tools != 0;
    st.level = GameLevel; st.tileset = tileset_cur + 1; st.output = sound_output;
    st.fxvol = sound_fx_vol; st.ambvol = sound_amb_vol;
    for (int i = 0; i < 4; i++) if (!strcmp(pref_lang, code[i])) st.lang = i;
    st.lang_labels = lang; st.set_labels = sets; st.out_labels = outs;
    old = st;
    memset(&h, 0, sizeof h);
    h.refresh = refresh_pending; h.shared_sigs = 1UL << idcmp_port->mp_SigBit; h.blit = nc_blit;
    h.test_shot = dbg_settings_test > 0 && dbg_dump[0] ? screen_shot : NULL;
    h.answer_self = dbg_settings_test < 0 ? -dbg_settings_test : 0;
    h.live = settings_live;
    InitRequester(&blk);
    blocked = Request(&blk, win);
    r = settings_dialog(win, &st, &h);
    if (blocked) EndRequest(&blk, win);
    refresh_pending();
    UserSoundOn = old.on[ST_SOUND]; ambient_on = old.on[ST_AMBIENT];   /* settings_live changed these: back to the start, OK sets them below */
    sound_fx_vol = old.fxvol; sound_amb_vol = old.ambvol;
    if (r != 1) { if (sound_output != old.output) sound_set_output(old.output); return 0; }
    for (int i = 0; i < ST_N; i++)
        if (st.on[i] != old.on[i]) { struct MenuItem it; memset(&it, 0, sizeof it); it.Flags = st.on[i] ? CHECKED : 0; do_command(cmd[i], win, &it); }
    if (st.level != old.level) do_command(CMD_LEVEL + st.level, win, NULL);
    if (st.output != sound_output) sound_set_output(st.output);
    sound_fx_vol = st.fxvol; sound_amb_vol = st.ambvol;
    if (st.tileset != old.tileset) { do_command(CMD_TILESET + st.tileset, win, NULL); menus_rebuild(); }   /* the check mark in Display > Graphics set */
    if (st.lang != old.lang) do_command(CMD_LANG + st.lang, win, NULL);
    prefs_save();
    full_redraw = 1; toolbar_dirty = demand_dirty = 1; tb_label_only = 0;
    return 1;
}

static void budget_tick(void)                    /* the budget window is open: the ambient sounds go on (AHI needs its chunks) */
{
    ambient_update();
    ambient_tick(); ambient_tick(); ambient_tick();
}

static void budget_window(struct Window *win)   /* the core asked for the budget (yearly or menu): the window, then resume */
{
    struct budget_view v;
    struct newcity_hooks h;
    struct Requester blk;
    int blocked, r;
    memset(&v, 0, sizeof v);
    budget_fill(&v);
    v.pen_field = PEN_BAR; v.pen_text = PEN_TEXT; v.pen_red = PEN_V_RED; v.pen_green = PEN_V_LGREEN;
    if (planar16) { v.pen_field = lut16[PEN_BAR]; v.pen_text = lut16[PEN_TEXT]; v.pen_red = lut16[PEN_V_RED]; v.pen_green = lut16[PEN_V_LGREEN]; }
    memset(&h, 0, sizeof h);
    h.refresh = refresh_pending; h.shared_sigs = 1UL << idcmp_port->mp_SigBit; h.blit = nc_blit;
    h.test_shot = dbg_budget_test && dbg_dump[0] ? screen_shot : NULL;
    h.tick = budget_tick; h.step = budget_step;
    if (dbg_budget_test == 2) { budget_step(&v, 0, 1); budget_step(&v, 3, -1); budget_step(&v, 3, -1); }   /* test budgetstep: tax +1, police -10 % */
    InitRequester(&blk);
    blocked = Request(&blk, win);
    r = budget_dialog(win, &v, &h);
    if (blocked) EndRequest(&blk, win);
    refresh_pending();
    budget_close(r == 1, v.autob);
    if (r < 0) logmsg("budget: no window (GadTools)");
    menu_sync_pending = 1;                       /* Auto Budget may have changed */
    full_redraw = 1;
}


/* the list of the graphics sets that can be deleted (Display > Manage graphics sets > Delete graphics set...): the index of
 * the chosen one, -1 = cancelled; without GadTools: the set in use, if it is not Micropolis */
static int delset_window(struct Window *win)
{
    struct newcity_hooks h;
    struct Requester blk;
    const char *names[TS_MAX];
    int n = tileset_count(), r, blocked;
    if (n > TS_MAX) n = TS_MAX;
    for (int i = 0; i < n; i++) names[i] = tileset_name(i);
    if (!GadToolsBase || !idcmp_port) return tileset_cur;
    memset(&h, 0, sizeof h);
    h.refresh = refresh_pending; h.shared_sigs = 1UL << idcmp_port->mp_SigBit; h.blit = nc_blit;
    h.test_shot = dbg_del_yes && dbg_dump[0] ? screen_shot : NULL; h.answer_self = dbg_del_yes;
    InitRequester(&blk);
    blocked = Request(&blk, win);                          /* no clicks into the game while the window is open */
    r = list_dialog(win, T("Delete graphics set"), T("Which graphics set to delete?"), names, n, dbg_del_yes ? dbg_del_pick : tileset_cur, T("Delete..."), &h);
    if (blocked) EndRequest(&blk, win);
    refresh_pending();
    return r == -1 ? tileset_cur : r < 0 ? -1 : r;
}

static int new_city_dialog(struct Window *win)              /* 1 = a new city was made, 0 = cancelled */
{
    struct newcity nc;
    struct newcity_hooks h;
    struct Requester blk;
    int r, blocked;
    if (!GadToolsBase || !idcmp_port) { newcity_apply_terrain(pref_terrain); new_city_now(-1); return 1; }
    memset(&nc, 0, sizeof nc);
    snprintf(nc.name, sizeof nc.name, "%s", T("Newtown"));
    nc.level = pref_level;
    memcpy(nc.terrain, pref_terrain, sizeof nc.terrain);
    nc.seed = Rand16();
    h.refresh = refresh_pending; h.shared_sigs = 1UL << idcmp_port->mp_SigBit; h.blit = nc_blit;
    h.test_shot = dbg_newcity_test ? screen_shot : NULL;
    InitRequester(&blk);
    blocked = Request(&blk, win);                          /* no clicks into the game while the window is open */
    r = newcity_dialog(win, &nc, &h);
    if (blocked) EndRequest(&blk, win);
    refresh_pending();
    if (r < 0) { logmsg("New City window: cannot open, a random map"); newcity_apply_terrain(pref_terrain); new_city_now(-1); return 1; }
    if (r == 0) return 0;
    pref_level = nc.level;
    memcpy(pref_terrain, nc.terrain, sizeof pref_terrain);
    if (!dbg_newcity_test) prefs_save();
    newcity_apply_terrain(nc.map_terrain);                 /* the map of the preview, even if a setting was changed after it */
    new_city_now(nc.seed);
    if (newcity_map_sum() != nc.sum) logmsg("New City: the map differs from the preview");
    strcpy(city_name_buf, nc.name[0] ? nc.name : T("Newtown"));
    setAnyCityName(city_name_buf);
    { char b[80]; sprintf(b, "New City: seed %d, level %d, terrain %d %d %d %d", nc.seed, nc.level, nc.map_terrain[0], nc.map_terrain[1], nc.map_terrain[2], nc.map_terrain[3]); logmsg(b); }
    return 1;
}

static int ask_quit(struct Window *win)                 /* 1 = quit now, 0 = stay */
{
    char path[256];
    int r;
    if (!tool_used && (long)CityTime == clean_time) return 1;       /* nothing to lose */
    r = easy(win, T("Quit Micropolis?\nThe city has changed since it was last saved."), T("Save and quit|Quit|Cancel"));
    if (r == 2) return 1;
    if (r != 1) return 0;
    if (CityFileName) { strncpy(path, CityFileName, sizeof path - 1); path[sizeof path - 1] = 0; }
    else if (!ask_file(win, 1, path, sizeof path)) return 0;
    else { size_t l = strlen(path); if (l < 4 || strcasecmp(path + l - 4, ".cty")) strncat(path, ".cty", sizeof path - l - 1); }
    save_city(win, path);
    return save_state == 1;
}

static int pick_scenario(struct Window *win)             /* 1..8, 0 = back */
{
    static const char *const nm[8] = { N_("Dullsville 1900"), N_("San Francisco 1906"), N_("Hamburg 1944"), N_("Bern 1965"), N_("Tokyo 1957"), N_("Detroit 1972"), N_("Boston 2010"), N_("Rio de Janeiro 2047") };
    char g[160];
    for (int page = 0; ; page = (page + 1) % 3) {
        int r;
        if (page == 0) sprintf(g, "%s|%s|%s|%s", T(nm[0]), T(nm[1]), T(nm[2]), T("More..."));
        else if (page == 1) sprintf(g, "%s|%s|%s|%s", T(nm[3]), T(nm[4]), T(nm[5]), T("More..."));
        else sprintf(g, "%s|%s|%s", T(nm[6]), T(nm[7]), T("Back"));
        r = easy(win, T("Choose a scenario:"), g);
        if (page < 2) { if (r >= 1 && r <= 3) return page * 3 + r; }
        else { if (r == 1) return 7; if (r == 2) return 8; return 0; }
    }
}

static void start_choice_ask(struct Window *win)
{
    char path[256];
    for (;;) {
        int r = easy(win, T("Welcome to Micropolis!\nWhat do you want to start with?"), T("New city|Load city...|Scenario...|Current city"));
        if (r == 1) { if (new_city_dialog(win)) return; }       /* Cancel: back to this menu */
        if (r == 2 && ask_file(win, 0, path, sizeof path)) {
            int lr = city_load_any(path);
            if (lr != CITY_FAILED) {
                undo_clear(); EraseOverlay(); recenter(); after_load(); speed_from_file(); city_imported = lr == CITY_IMPORTED;
                if (city_imported) snprintf(status_msg, sizeof status_msg, T("Imported %s from the original SimCity"), CityName ? CityName : path);
                else snprintf(status_msg, sizeof status_msg, T("Loaded %s"), path);
                return;
            }
        }
        else if (r == 3) { int sc = scenario_window(win); if (sc) { do_command(CMD_SCEN + sc, win, NULL); return; } }
        else return;                                       /* Current city (the default one) */
    }
}

static void start_choice(struct Window *win)             /* what to start with */
{
    logmsg_t("start menu");
    easy_centered = 1;                                     /* the start menu and the requesters it leads to */
    start_choice_ask(win);
    easy_centered = 0;
}

static void clamp_view(void)
{
    if (view_x > WORLD_X - VIEW_COLS) view_x = WORLD_X - VIEW_COLS;
    if (view_y > WORLD_Y - VIEW_ROWS) view_y = WORLD_Y - VIEW_ROWS;
    if (view_x < 0) view_x = 0;
    if (view_y < 0) view_y = 0;
}

/* ---------- errors, tooltypes, screen mode ---------- */
static void fail(const char *fmt, ...)
{
    char msg[300];
    va_list ap;
    va_start(ap, fmt);
    vsprintf(msg, fmt, ap);
    va_end(ap);
    printf("Micropolis: %s\n", msg);
    logmsg(msg);
    if (IntuitionBase) {
        struct EasyStruct es;
        es.es_StructSize = sizeof(struct EasyStruct); es.es_Flags = 0;
        es.es_Title = (CONST_STRPTR)"Micropolis"; es.es_TextFormat = (CONST_STRPTR)"%s"; es.es_GadgetFormat = (CONST_STRPTR)T("OK");
        {   ULONG args[1];
            args[0] = (ULONG)msg;
            EasyRequestArgs(NULL, &es, NULL, (APTR)args);
        }
    }
}

static int req_w = 640, req_h = 480;      /* wanted screen size: ToolType SIZE=WxH */
static int ask_mode_flag;                 /* argument ASK / ToolType MODE=ASK: ask now, whatever the saved setting says */
static int size_forced;                   /* SIZE= given: use exactly that size, do not ask */

/* ToolTypes of the program's icon (PROGDIR:Micropolis.info); CLI arguments work as well */
static char tt_city[200];
static int  tt_debug;
static int  force_depth;                 /* depth=NN argument for testing other screen depths */
static int  blit_arg(const char *v)      /* BLIT= tooltype / blit= argument: how the picture reaches an RTG screen */
{
    if (!strcasecmp(v, "wpa")) return BM_WPA;
    if (!strcasecmp(v, "p96")) return BM_P96;
    if (!strcasecmp(v, "chunky")) return BM_CHUNKY;
    if (!strcasecmp(v, "atlas")) return BM_ATLAS;
    if (!strcasecmp(v, "wcp")) { own_c2p = 0; return BM_WPA; }      /* chipset: WriteChunkyPixels only (as up to 0.8.20) */
    return BM_AUTO;
}

static void read_tooltypes(int argc, char **argv)
{
    c2p_wide = 0;                                            /* chipset screens: 16 pixel c2p; BLIT=auto also tries 32 on a 68040/060 (see auto_kinds) */
    IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 37);
    if (IconBase) {
        struct DiskObject *dobj = GetDiskObject((CONST_STRPTR)"PROGDIR:Micropolis");
        if (dobj) {
            STRPTR v;
            if (dobj->do_ToolTypes) {
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"CITY"))) { strncpy(tt_city, (char *)v, sizeof tt_city - 1); }
                if (FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"DEBUG")) tt_debug = 1;
                if (FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"BLITTEST")) tt_debug = dbg_blit_test = 1;   /* the blit test, with the log */
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"SIZE"))) { sscanf((char *)v, "%dx%d", &req_w, &req_h); size_forced = 1; }
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"LANGUAGE"))) { strncpy(arg_lang, (char *)v, sizeof arg_lang - 1); }
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"MODE")) && !strcasecmp((char *)v, "ASK")) ask_mode_flag = 1;
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"BLIT"))) blit_mode = blit_arg((char *)v);
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"MERGE"))) { merge_waste = atoi((char *)v); merge_given = 1; }
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"C2P"))) { c2p_wide = atoi((char *)v) == 32; c2p_forced = 1; }
                if ((v = FindToolType((CONST_STRPTR *)dobj->do_ToolTypes, (CONST_STRPTR)"DEPTH"))) force_depth = atoi((char *)v);
            }
            FreeDiskObject(dobj);
        }
    }
    for (int i = 1; i < argc; i++) {                     /* argc == 0 (Workbench): argv is not a string vector */
        if (!strcasecmp(argv[i], "debug")) tt_debug = 1;
        if (!strcasecmp(argv[i], "blittest")) tt_debug = dbg_blit_test = 1;     /* early: it needs the Picasso96API */
        else if (!strncasecmp(argv[i], "depth=", 6)) force_depth = atoi(argv[i] + 6);
        else if (!strncasecmp(argv[i], "size=", 5)) { sscanf(argv[i] + 5, "%dx%d", &req_w, &req_h); size_forced = 1; }
        else if (!strcasecmp(argv[i], "ask")) ask_mode_flag = 1;
        else if (!strcasecmp(argv[i], "atlasdirect")) dbg_atlas_direct = 1;
        else if (!strncasecmp(argv[i], "atlasdump=", 10)) strncpy(dbg_atlas_dump, argv[i] + 10, sizeof dbg_atlas_dump - 1);
        else if (!strncasecmp(argv[i], "lang=", 5)) strncpy(arg_lang, argv[i] + 5, sizeof arg_lang - 1);
        else if (!strncasecmp(argv[i], "blit=", 5)) blit_mode = blit_arg(argv[i] + 5);
        else if (!strncasecmp(argv[i], "merge=", 6)) { merge_waste = atoi(argv[i] + 6); merge_given = 1; }
        else if (!strncasecmp(argv[i], "c2p=", 4)) { c2p_wide = atoi(argv[i] + 4) == 32; c2p_forced = 1; }
    }
}

/* Sensible modes only: RTG modes between 640x480 and 800x600 with a 4:3 / 5:4 shape and at least 8 bit, and chipset
 * (OCS/ECS/AGA) modes of at least 640x400 with 8 bit (AGA, 256 colours). */
static int relax_filter;                  /* the card has no mode that passes the strict rules: accept any RTG mode >= 640x480 */

static int is_rtg(ULONG id) { return CyberGfxBase && IsCyberModeID(id); }

/* size and depth of a mode: RTG through cybergraphics, chipset modes through the display database (depth = what the chipset can do) */
static int mode_dims(ULONG id, long *w, long *h, long *d)
{
    if (is_rtg(id)) {
        *w = (long)GetCyberIDAttr(CYBRIDATTR_WIDTH, id); *h = (long)GetCyberIDAttr(CYBRIDATTR_HEIGHT, id);
        *d = (long)GetCyberIDAttr(CYBRIDATTR_DEPTH, id);
        return 1;
    } else {
        struct DimensionInfo di;
        struct DisplayInfo dp;
        memset(&di, 0, sizeof di); memset(&dp, 0, sizeof dp);
        if (GetDisplayInfoData(NULL, (UBYTE *)&dp, sizeof dp, DTAG_DISP, id) <= 0) return 0;
        if (dp.NotAvailable || (dp.PropertyFlags & (DIPF_IS_HAM | DIPF_IS_EXTRAHALFBRITE | DIPF_IS_DUALPF | DIPF_IS_FOREIGN))) return 0;
        if (GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DIMS, id) <= 0) return 0;
        *w = (long)(di.Nominal.MaxX - di.Nominal.MinX + 1); *h = (long)(di.Nominal.MaxY - di.Nominal.MinY + 1);
        *d = (long)di.MaxDepth;
        return 1;
    }
}

static int mode_ok(ULONG id)
{
    long w, h, d;
    if (id == INVALID_ID) return 0;
    if (!mode_dims(id, &w, &h, &d)) return 0;
    if (!is_rtg(id)) {                                     /* chipset: AGA 256 colours / ECS 16 colours, bitplanes through WriteChunkyPixels (graphics.library 40) */
        if (GfxBase->LibNode.lib_Version < 40) return 0;
        return w >= 640 && w <= MAX_W && h >= 400 && h <= MAX_H && d >= 4;
    }
    if (w < 640 || h < 480 || d < 8) return 0;
    if (relax_filter) return 1;
    if (w > MAX_W || h > MAX_H) return 0;
    return w * 10 >= h * 12 && w * 10 <= h * 14;          /* aspect ratio 1.2 .. 1.4 */
}

/* does the card offer any RTG mode that passes the strict rules? (the names of the modes do not matter, only size and depth) */
static void check_filter(void)
{
    ULONG m = INVALID_ID;
    int n = 0;
    relax_filter = 0;
    if (!CyberGfxBase) return;
    while ((m = NextDisplayInfo(m)) != INVALID_ID) n += is_rtg(m) && mode_ok(m);
    if (!n) { relax_filter = 1; logmsg("no mode passes the strict screen mode rules: accepting any RTG mode >= 640x480"); }
}

/* asl filter hook: called with A0 = hook, A2 = requester, A1 = display mode id; TRUE = show the mode */
static ULONG mode_filter(register struct Hook *h __asm("a0"), register APTR req __asm("a2"), register ULONG id __asm("a1"))
{
    return mode_ok(id) ? 1 : 0;
}

/* screen mode requester (asl.library): returns the chosen RTG mode id, its size and depth; INVALID_ID if cancelled */
static ULONG ask_mode(int *w, int *h, int *depth)
{
    ULONG id = INVALID_ID;
    struct ScreenModeRequester *sr;
    static struct Hook filter_hook;
    if (!AslBase) return INVALID_ID;
    filter_hook.h_Entry = (ULONG (*)())mode_filter;
    sr = (struct ScreenModeRequester *)AllocAslRequestTags(ASL_ScreenModeRequest,
            ASLSM_TitleText, (ULONG)T("Micropolis: choose a screen mode (RTG 640x480 up to 800x600, AGA from 640x400)"),
            ASLSM_MinWidth, 640, ASLSM_MinHeight, 400, ASLSM_MinDepth, 4,
            ASLSM_InitialDisplayID, (pref_mode != 0xffffffffUL) ? pref_mode : 0,
            ASLSM_FilterFunc, (ULONG)&filter_hook, TAG_DONE);
    if (sr) {
        for (int tries = 0; tries < 5; tries++) {
            if (!AslRequest(sr, NULL)) break;                      /* cancelled */
            if (mode_ok(sr->sm_DisplayID)) {
                id = sr->sm_DisplayID;
                /* size and depth come from the mode itself: the requester's own width/height fields default to 640x480 */
                {   long lw, lh, ld; mode_dims(id, &lw, &lh, &ld); *w = (int)lw; *h = (int)lh; *depth = is_rtg(id) ? (int)ld : ld >= 8 ? 8 : 4; }
                break;
            }
            {   struct EasyStruct es;                              /* the list also holds the Amiga chipset modes */
                es.es_StructSize = sizeof(struct EasyStruct); es.es_Flags = 0;
                es.es_Title = (CONST_STRPTR)"Micropolis"; es.es_TextFormat = (CONST_STRPTR)T("That is not a usable screen mode.\nPlease choose one of the listed modes\n(RTG 640x480 up to 800x600, AGA from 640x400).");
                es.es_GadgetFormat = (CONST_STRPTR)T("Choose again");
                EasyRequestArgs(NULL, &es, NULL, NULL);
            }
        }
        FreeAslRequest(sr);
    }
    return id;
}

/* the best RTG mode for the wanted picture size (640x480 unless SIZE= says otherwise): 8 bit first (palette), otherwise a deeper one through a colour table */
static ULONG pick_mode(int *depth_out)
{
    static const int order[] = { 8, 16, 15, 24, 32 };
    for (int k = 0; k < 5; k++) {
        int d = order[k];
        ULONG id;
        if (force_depth && d != force_depth) continue;
        if (!CyberGfxBase) break;
        id = BestCModeIDTags(CYBRBIDTG_NominalWidth, req_w, CYBRBIDTG_NominalHeight, req_h, CYBRBIDTG_Depth, d, TAG_DONE);
        if (id == INVALID_ID || !IsCyberModeID(id)) continue;
        if (GetCyberIDAttr(CYBRIDATTR_WIDTH, id) < req_w || GetCyberIDAttr(CYBRIDATTR_HEIGHT, id) < req_h) continue;
        *depth_out = (int)GetCyberIDAttr(CYBRIDATTR_DEPTH, id);
        return id;
    }
    if (!force_depth || force_depth == 8 || force_depth == 4) {      /* no RTG card (or no mode): the best chipset mode (AGA 256 colours, otherwise ECS 16 colours) */
        for (int d = 8; d >= 4; d -= 4) {
            ULONG id = BestModeID(BIDTAG_NominalWidth, req_w, BIDTAG_NominalHeight, req_h, BIDTAG_Depth, d, TAG_DONE);
            long w_ = 0, h_ = 0, d_ = 0; char b[100];
            int ok_ = id != INVALID_ID && !is_rtg(id) && mode_dims(id, &w_, &h_, &d_) && mode_ok(id);
            sprintf(b, "chipset best mode for depth %d: 0x%08lx, %ldx%ld, depth %ld (%s)", d, (unsigned long)id, w_, h_, d_, ok_ ? "ok" : "rejected"); logmsg(b);
            if (ok_) { *depth_out = d_ >= 8 ? 8 : 4; return id; }
        }
    }
    return INVALID_ID;
}

static int real_main(int argc, char **argv)
{
    /* argc == 0: started from Workbench, argv is not a string vector */
    const char *city;
    char city_buf[220] = "";
    int rc = 10, test_mode, depth = 8;
    struct Screen *scr = NULL;
    struct Window *win = NULL;
    struct Menu *menu = NULL;
    APTR vi = NULL;
    ULONG id;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    if (!IntuitionBase || !GfxBase) { printf("Micropolis needs AmigaOS 3.0 or newer.\n"); goto out; }
    read_tooltypes(argc, argv);
    prefs_load();
    debug_log = tt_debug;
    if (argc > 1 && strcasecmp(argv[1], "debug") && strncasecmp(argv[1], "depth=", 6) && strncasecmp(argv[1], "size=", 5) && strcasecmp(argv[1], "ask") && strncasecmp(argv[1], "lang=", 5)
        && strncasecmp(argv[1], "blit=", 5) && strncasecmp(argv[1], "merge=", 6)) {
        city = argv[1];                                  /* given on the command line: relative to the current directory */
        city_given = 1;
    } else {                                             /* default / CITY tooltype: relative to the program's drawer */
        const char *c = tt_city[0] ? tt_city : "cities/haight.cty";
        city_given = tt_city[0] != 0;
        if (strchr(c, ':')) strncpy(city_buf, c, sizeof city_buf - 1);
        else sprintf(city_buf, "PROGDIR:%.180s", c);
        city = city_buf;
    }
    test_mode = argc > 2 && !strcmp(argv[2], "test");
    l10n_init(arg_lang[0] ? arg_lang : pref_lang);
    CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 40);
    GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 37);
    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 37);
    KeymapBase = OpenLibrary((CONST_STRPTR)"keymap.library", 36);
    AmigaGuideBase = OpenLibrary((CONST_STRPTR)"amigaguide.library", 34);
    { char b[80]; struct Task *t = FindTask(NULL);
      sprintf(b, "stack: %ld bytes", (long)((char *)t->tc_SPUpper - (char *)t->tc_SPLower)); logmsg(b); }
    logmsg("start");
    if (!CyberGfxBase) logmsg("no cybergraphics.library: chipset screen modes only");
    logmsg("libs ok");
    if (!load_assets()) {
        fail(T("Cannot find the program data (res drawer).\nPlease keep the Micropolis program, its res and\ncities drawers together in one drawer."));
        goto out;
    }

    logmsg("assets ok");
    HomeDir = ""; ResourceDir = "PROGDIR:res"; HostName = "amiga";
    sim = MakeNewSim();
    logmsg("sim made");
    sim_init();
    logmsg("sim_init done");
    {   int lr = city_load_any(city);                     /* a .cty file, or a city of the original SimCity */
        if (lr == CITY_FAILED) { fail(T("Cannot load the city file '%s'."), city); goto out; }
        city_imported = lr == CITY_IMPORTED;
    }
    logmsg("city loaded");
    clean_time = (long)CityTime; tool_used = 0;
    if (CityTax == 0) CityTax = 7;                        /* the default city (haight.cty) was saved with 0 %; the original starts with 7 % */
    sprintf(status_msg, "Micropolis %s (%s)", VERSION, BUILD_REV);
    view_x = WORLD_X / 2 - VIEW_COLS / 2;
    view_y = WORLD_Y / 2 - VIEW_ROWS / 2;
    clamp_view();

    if (pref_fxvol >= 0) sound_fx_vol = pref_fxvol;
    if (pref_ambvol >= 0) sound_amb_vol = pref_ambvol;
    for (int o = 0; o < N_OPT; o++) if (pref_opt[o] >= 0) opt_set(o, pref_opt[o]);     /* saved options (before the menus are built) */
    logmsg("view set");
    if (test_mode) { logmsg("test mode: stop before opening the screen"); rc = 0; goto out; }
    check_filter();
    if (size_forced) {                                    /* SIZE= : exactly that, no questions */
        id = pick_mode(&depth);
    } else {
        int use_saved = !ask_mode_flag && !pref_ask && pref_mode != 0xffffffffUL && mode_ok(pref_mode);
        if (use_saved) {                                  /* "always use this mode" */
            id = pref_mode;                                   /* size and depth from the mode (older prefs files saved the wrong size) */
            {   long lw, lh, ld; mode_dims(id, &lw, &lh, &ld); req_w = (int)lw; req_h = (int)lh; depth = is_rtg(id) ? (int)ld : ld >= 8 ? 8 : 4; }
        } else {
            int w = 0, h = 0, d = 8;
            id = ask_mode(&w, &h, &d);
            if (id == INVALID_ID) {                       /* cancelled or no requester: take the default mode */
                logmsg("mode requester cancelled: default mode");
                id = pick_mode(&depth);
            } else {
                struct EasyStruct es;
                ULONG args[3];
                req_w = w; req_h = h; depth = d;
                es.es_StructSize = sizeof(struct EasyStruct); es.es_Flags = 0;
                es.es_Title = (CONST_STRPTR)"Micropolis"; es.es_TextFormat = (CONST_STRPTR)T("Always use this screen mode (%ldx%ld, %ld bit)?\nOptions > \"Ask for screen mode at start\" turns the question on again.");
                es.es_GadgetFormat = (CONST_STRPTR)T("Always use it|Ask me next time");
                args[0] = (ULONG)w; args[1] = (ULONG)h; args[2] = (ULONG)d;
                pref_ask = EasyRequestArgs(NULL, &es, NULL, (APTR)args) ? 0 : 1;
                pref_mode = id; pref_w = w; pref_h = h; pref_depth = d;
                prefs_save();
            }
        }
    }
    if (id == INVALID_ID) {
        fail(T("No suitable screen mode found.\nMicropolis needs a mode of at least 640x480 pixels\nwith 8, 15, 16, 24 or 32 bit colour (RTG)\nor an AGA mode of at least 640x400 pixels."));
        goto out;
    }
    scr_w = req_w < 640 ? 640 : req_w > MAX_W ? MAX_W : req_w;           /* requested screen size */
    scr_h = req_h < 400 ? 400 : req_h > MAX_H + 16 ? MAX_H + 16 : req_h;
    true_color = depth > 8;
    planar = !is_rtg(id);
    planar16 = planar && depth < 8;
    tileset_prefer16 = planar16;                               /* of a pair of graphics sets: the ECS version */
    tileset_scan();                                            /* graphics sets imported from the original SimCity disks */
    if (pref_tileset[0]) apply_tileset(tileset_find(pref_tileset));
    if (planar16) build_pal16();
    scr_mode_shown = (int)id; scr_depth_shown = depth;
    { char b[100]; sprintf(b, "screen mode 0x%08lx, depth %d", (unsigned long)id, depth); logmsg(b); }
    {   /* palette screens get Workbench-like window pens from our palette (grey borders, blue title bars) */
        static UWORD pens[] = { 0, PEN_GREY, 0, PEN_TEXT, 0, PEN_BTN, PEN_TEXT, PEN_GREY, PEN_TEXT, 0, PEN_GREY, 0, (UWORD)~0 };
        UWORD *pens_p = pens;
        static UWORD tc_pens[] = { 0, 1, 0, 2, 0, 3, 2, 1, 2, 0, 1, 0, (UWORD)~0 };     /* true colour screens: system pens 0..3 = black, grey, white, blue, so that the menus look like on a palette screen */
        ULONG pen_tag = SA_Pens;
        if (true_color || planar16) pens_p = tc_pens;
        /* several tries: some drivers want the mode's own size, the other depth number for 24/32 bit modes (the cybergraphics depth of
         * a 32 bit BGRA mode is 24 on one card, 32 on another), or no pens; every failure is logged with its error code */
        static const struct { int own_size, depth_alt, pens; } tries[] = { {0,0,1}, {1,0,1}, {0,1,1}, {1,1,1}, {1,0,0}, {1,1,0} };
        for (int k = 0; k < 6 && !scr; k++) {
            int d = depth;
            ULONG err = 0;
            if (tries[k].depth_alt) { if (depth == 24) d = 32; else if (depth == 32) d = 24; else continue; }
            if (k) { char b[100]; sprintf(b, "OpenScreen failed: try %d (own size %d, depth %d, pens %d)", k, tries[k].own_size, d, tries[k].pens); logmsg(b); }
            scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, d, SA_Title, (ULONG)"Micropolis", SA_ShowTitle, TRUE, SA_Draggable, TRUE,
                                 SA_Interleaved, planar ? TRUE : FALSE,   /* chipset: all planes of a row next to each other, so a scroll blit moves them together (no colour mix while scrolling) */
                                 SA_ErrorCode, (ULONG)&err,
                                 tries[k].own_size ? TAG_IGNORE : SA_Width, scr_w, tries[k].own_size ? TAG_IGNORE : SA_Height, scr_h,
                                 tries[k].pens ? pen_tag : TAG_IGNORE, (ULONG)pens_p, TAG_DONE);
            if (!scr) { char b[100]; sprintf(b, "OpenScreen error code %lu", (unsigned long)err); logmsg(b); }
            else if (d != depth) { depth = d; scr_depth_shown = d; }
        }
    }
    if (!scr) { fail(T("Cannot open the screen (mode 0x%08lx, %d bit)."), (unsigned long)id, depth); goto out; }
    g_scr = scr;
    logmsg("screen open");
    if (planar) logmsg((GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_INTERLEAVED) ? "bitmap: interleaved" : "bitmap: not interleaved");
    {   struct DrawInfo *dri = GetScreenDrawInfo(scr);                 /* which pens will the menus use? (they are inverted when highlighted) */
        if (dri) {
            char b[160]; int n = dri->dri_NumPens < 12 ? dri->dri_NumPens : 12;
            strcpy(b, "pens:");
            for (int i = 0; i < n; i++) sprintf(b + strlen(b), " %d", (int)dri->dri_Pens[i]);
            logmsg(b);
            FreeScreenDrawInfo(scr, dri);
        }
    }
    {   /* the game picture fills the screen below the title bar */
        int top = scr->BarHeight + 1;
        scr_w = scr->Width > MAX_W ? MAX_W : scr->Width;
        scr_h = scr->Height - top > MAX_H ? MAX_H : scr->Height - top;
        view_cols = (scr_w - TB_W) / 16; view_rows = (scr_h - BAR_H) / 16;
        fb = AllocVec(scr_w * scr_h, MEMF_ANY | MEMF_CLEAR);
        scratch = AllocVec(SCRATCH_STRIDE * MAX_H, MEMF_ANY | MEMF_CLEAR);
        if (!fb || !scratch) { fail(T("Not enough memory for a %dx%d screen."), scr_w, scr_h); goto out; }
        recenter(); clamp_view();
        screen_palette(scr);
        idcmp_port = CreateMsgPort();
        if (!idcmp_port) { fail(T("Cannot create a message port.")); goto out; }
        win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, top, WA_Width, scr_w,
                             WA_Height, scr_h, WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_NewLookMenus, TRUE,
                             WA_ReportMouse, TRUE, WA_SimpleRefresh, TRUE, WA_IDCMP, 0, TAG_DONE);
        if (!win) { fail(T("Cannot open the game window.")); goto out; }
        win->UserPort = idcmp_port;
        ModifyIDCMP(win, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_MENUPICK | IDCMP_REFRESHWINDOW);
        main_window_ptr = win;
    }

    logmsg("window open");
    if (!planar) {
        if (blit_mode == BM_P96 || blit_mode == BM_ATLAS || blit_mode == BM_AUTO || dbg_blit_test) P96Base = OpenLibrary((CONST_STRPTR)"Picasso96API.library", 2);
        if (blit_mode == BM_P96 && (!P96Base || true_color)) { logmsg(P96Base ? "blit=p96: only on 8 bit screens" : "blit=p96: no Picasso96API.library"); blit_mode = BM_WPA; }
        if (blit_mode == BM_CHUNKY && true_color) { logmsg("blit=chunky: only on 8 bit screens"); blit_mode = BM_WPA; }
        if ((blit_mode == BM_ATLAS || blit_mode == BM_AUTO) && !atlas_make(scr)) blit_mode = BM_WPA;
    } else {                                                      /* chipset: WriteChunkyPixels, or the blitter from a tile atlas in chip RAM */
        if (blit_mode != BM_ATLAS && blit_mode != BM_AUTO) blit_mode = BM_WPA;
        if (blit_mode == BM_ATLAS && !atlas_make(scr)) blit_mode = BM_WPA;
        else if (blit_mode == BM_AUTO && !atlas_make(scr)) auto_phase = 1;   /* no chip RAM for the atlas: still the other ways */
        c2p_wide_default = c2p_wide;
    }
    { char b[80]; sprintf(b, "blit: %s%s, merge %d%s", planar ? "chipset " : "", blit_name[blit_mode], merge_waste,
                          !planar ? "" : !own_c2p ? ", WriteChunkyPixels" : c2p_wide ? ", c2p 32 pixels" : ", c2p 16 pixels"); logmsg(b); }
    sound_init();
    if (pref_sndout) sound_set_output(pref_sndout);               /* AHI from the preferences (falls back to the system sound when the unit cannot be opened) */
    if (GadToolsBase) {
        menu = make_menus(scr, &vi);
        g_menu = menu;
        if (menu) SetMenuStrip(win, menu);
    }
    editor.tool_state = queryState; editor.tool_state_save = -1;
    SetGameLevel((short)pref_level);
    speed_from_file();                                    /* the speed the city was saved with (paused: medium) */
    for (int ai = 1; ai < argc; ai++) if (!strncmp(argv[ai], "quit=", 5)) dbg_quit_loops = atoi(argv[ai] + 5) * 50;
    for (int ai = 1; ai < argc; ai++) if (!strncmp(argv[ai], "load=", 5) && strchr(argv[ai], ',')) {
        dbg_load_loops = atoi(argv[ai] + 5) * 50; strncpy(dbg_load_path, strchr(argv[ai], ',') + 1, sizeof dbg_load_path - 1); }
    start_pending = start_menu && !city_given && argc <= 2;     /* ask only when no city was given (argument or CITY tooltype), never in test runs */
    for (int di = 3; di < argc; di++) {                          /* debug options, any number, any order (arguments 3 and up) */
        const char *a = argv[di];
        if (!strncmp(a, "scroll=", 7)) { dbg_scroll = atoi(a + 7); setSpeed(0); }   /* debug: scroll test */
        if (!strcmp(a, "vblwait")) dbg_vbl_always = 1;
        if (!strcmp(a, "scrollcheck")) dbg_scrollcheck = 1;
        if (!strcmp(a, "scrollback")) dbg_scroll_dir = -1;            /* debug: see dbg_scrollcheck */                 /* debug: wait for the vertical blank after every pass, as up to 0.8.19 */
        if (!strncmp(a, "jump=", 5)) { int jx = 0, jy = 0; sscanf(a + 5, "%d,%d", &jx, &jy); view_x = jx; view_y = jy; clamp_view(); setSpeed(0); }
        if (!strncmp(a, "sound=", 6)) sound_play(a + 6);               /* debug: play a sound at start */
        if (!strncmp(a, "scen=", 5)) { int n = atoi(a + 5); LoadScenario((short)n); recenter(); notice_show(n); }   /* debug: start a scenario */
        if (!strncmp(a, "miniview=", 9)) { mini_view = atoi(a + 9) % MINI_VIEWS; mini_dirty = 1; }   /* debug: the mini map's view */
        if (!strcmp(a, "ministeady")) dbg_mini_steady = 1;    /* debug: the problem marks do not blink (for pictures) */
        if (!strcmp(a, "querytest")) {                       /* debug: the query window with bad values (colours) */
            static const char *const v[6] = { "Industrial", "Very High", "Slum", "Dangerous", "Heavy", "Declining" };
            for (int k = 0; k < 6; k++) strcpy(query_f[k], v[k]);
            query_visible = 1; query_dirty = 1;
        }
        if (!strncmp(a, "query=", 6)) { int qx = 60, qy = 50; sscanf(a + 6, "%d,%d", &qx, &qy); doZoneStatus((short)qx, (short)qy); }   /* debug */
        if (!strcmp(a, "modes")) {               /* debug: which display modes pass the filter */
            ULONG m = INVALID_ID; int n = 0;
            while ((m = NextDisplayInfo(m)) != INVALID_ID) {
                long w_, h_, d_; if (mode_ok(m) && mode_dims(m, &w_, &h_, &d_)) { char lb[90]; sprintf(lb, "mode ok: 0x%08lx %ldx%ld %ld bit", (unsigned long)m, w_, h_, d_); logmsg(lb); n++; }
            }
            { char lb[40]; sprintf(lb, "modes accepted: %d", n); logmsg(lb); }
        }
        if (!strcmp(a, "quake")) { MakeEarthquake(); }   /* debug */
        if (!strcmp(a, "monster")) { MakeMonster(); }    /* debug: the mini map's problems view */
        if (!strcmp(a, "flood")) { MakeFlood(); }        /* debug */
        if (!strcmp(a, "help")) show_help();
        if (!strcmp(a, "savetest")) { save_city(win, "PROGDIR:cities/savetest.cty"); logmsg(status_msg); }   /* debug */
        if (!strncmp(a, "hover=", 6)) tool_hover = atoi(a + 6);   /* debug */
        if (!strcmp(a, "nonotices")) opt_set(O_NOTICES, 0);        /* debug: messages only in the status line (screenshots) */
        if (!strcmp(a, "minidrag")) dbg_minidrag = 1;             /* debug: a drag in the mini map that moves the view one tile right per frame */
        if (!strcmp(a, "hoverwalk")) dbg_hoverwalk = 1;           /* debug: the hover moves to the next tool every frame, like a mouse wandering over the palette */
        if (!strcmp(a, "dozetest")) {                  /* debug: bulldoze a row of fields; the log shows the rumble ("sound: play rumble") */
            int bx = (view_x + 8) << 4, by = (view_y + 6) << 4;
            editor.tool_state = dozeState;
            ToolDown(&editor, bx, by); for (int k = 1; k <= 8; k++) ToolDrag(&editor, bx + k * 16, by); ToolUp(&editor, bx + 8 * 16, by);
            editor.tool_state = queryState;
        }
        if (!strcmp(a, "undotest")) {                  /* debug: draw a road, undo, redo, and say what happened to the map and the funds */
            int bx = (view_x + 8) << 4, by = (view_y + 6) << 4, n0 = 0, n1 = 0, n2 = 0, n3 = 0; char lb[120]; long f0, f1, f2, f3;
            for (int x = 0; x < WORLD_X; x++) for (int y = 0; y < WORLD_Y; y++) n0 += ((Map[x][y] & LOMASK) >= 64 && (Map[x][y] & LOMASK) < 80);
            f0 = (long)TotalFunds; editor.tool_state = roadState;
            undo_begin(); ToolDown(&editor, bx, by); for (int k = 1; k <= 8; k++) ToolDrag(&editor, bx + k * 16, by); ToolUp(&editor, bx + 8 * 16, by); undo_commit();
            for (int x = 0; x < WORLD_X; x++) for (int y = 0; y < WORLD_Y; y++) n1 += ((Map[x][y] & LOMASK) >= 64 && (Map[x][y] & LOMASK) < 80);
            f1 = (long)TotalFunds; do_command(CMD_UNDO, win, NULL);
            for (int x = 0; x < WORLD_X; x++) for (int y = 0; y < WORLD_Y; y++) n2 += ((Map[x][y] & LOMASK) >= 64 && (Map[x][y] & LOMASK) < 80);
            f2 = (long)TotalFunds; do_command(CMD_REDO, win, NULL);
            for (int x = 0; x < WORLD_X; x++) for (int y = 0; y < WORLD_Y; y++) n3 += ((Map[x][y] & LOMASK) >= 64 && (Map[x][y] & LOMASK) < 80);
            f3 = (long)TotalFunds;
            sprintf(lb, "undotest: road tiles %d -> %d -> undo %d -> redo %d; funds %ld -> %ld -> %ld -> %ld", n0, n1, n2, n3, f0, f1, f2, f3); logmsg(lb);
            editor.tool_state = queryState;
        }
        if (!strncmp(a, "chalk", 5)) {                 /* debug: a note on the map */
            int bx = (view_x + 8) << 4, by = (view_y + 6) << 4;
            editor.tool_state = chalkState;
            ToolDown(&editor, bx, by);
            for (int k = 1; k <= 40; k++) ToolDrag(&editor, bx + k * 5, by + (k % 10) * 6 + k);
            ToolUp(&editor, bx + 200, by + 60);
            if (!strcmp(a, "chalkerase")) { editor.tool_state = eraserState; ToolDown(&editor, bx + 100, by + 40); ToolUp(&editor, bx + 100, by + 40); }
            editor.tool_state = queryState;
        }   /* debug */
        if (!strncmp(a, "show=", 5)) debug_show = 1;
        if (!strcmp(a, "show=about")) { show_about(); dbg_about = 1; }
        if (!strncmp(a, "importset=", 10)) { static char m[300]; char b[340]; int n = tileset_import(a + 10, m, sizeof m); tileset_scan(); menus_rebuild(); snprintf(b, sizeof b, "importset: %d (%s), %d sets", n, m, tileset_count()); logmsg(b); }
        if (!strncmp(a, "tileset=", 8)) { char b[200]; int k = tileset_find(a + 8); sprintf(b, "tileset=%s: index %d of %d:", a + 8, k, tileset_count()); for (int i = 0; i < tileset_count(); i++) sprintf(b + strlen(b), " [%s|%s]", tileset_file(i), tileset_name(i)); logmsg(b); switch_tileset(k); }   /* debug: a graphics set by its file name ("" or unknown: Micropolis) */
        if (!strncmp(a, "templatein=", 11)) { char nm[40], o[80], b[160]; int r; tileset_template_target(a + 11, nm, sizeof nm, o, sizeof o); r = template_in(a + 11, nm, o); snprintf(b, sizeof b, "templatein: %s -> %s: %d", nm, o, r); logmsg(b); }   /* debug */
        if (!strncmp(a, "template=", 9)) { const char *e = save_tile_template(a + 9, 0); logmsg(e ? e : "template saved"); }
        if (!strncmp(a, "template16=", 11)) { const char *e = save_tile_template(a + 11, 1); logmsg(e ? e : "ECS template saved"); }   /* debug: the tile template without the requester */
        if (!strcmp(a, "shot")) dbg_shot = 1;
        if (!strcmp(a, "seticons")) { set_icons = 1; toolbar_dirty = 1; }   /* debug: the tool icons of the graphics set */
        if (!strncmp(a, "tool=", 5)) { editor.tool_state = atoi(a + 5); toolbar_dirty = 1; }   /* debug: choose a tool (0..17) */
        if (!strncmp(a, "spritetest=", 11)) {         /* debug: every frame of the moving objects on the map, paused: 1 = train (8 directions), helicopter, plane, ship; 2 = monster, tornado, explosion, bus */
            static const UBYTE t1[4][2] = { { TRA, 8 }, { COP, 8 }, { AIR, 11 }, { SHI, 8 } }, t2[4][2] = { { GOD, 16 }, { TOR, 3 }, { EXP, 6 }, { BUS, 4 } };
            static const UBYTE trf[8] = { 1, 2, 3, 4, 1, 2, 3, 4 }, trd[8] = { 0, 1, 2, 0, 2, 3, 0, 2 };   /* train: N E SE NE, S W NW SW */
            const UBYTE (*t)[2] = a[11] == '2' ? t2 : t1;
            setSpeed(0);
            for (int r = 0, row = 0; r < 4; r++)
                for (int f = 0; f < t[r][1]; f++) {
                    SimSprite *sp;
                    int col = f % 12;
                    if (f && !col) row++;
                    if (!(sp = MakeNewSprite(t[r][0], 0, 0))) continue;
                    sp->x = (view_x << 4) + 40 + col * 56 - sp->x_offset;
                    sp->y = (view_y << 4) + 40 + row * 72 - sp->y_offset;
                    sp->frame = t[r][0] == TRA ? trf[f] : f + 1;
                    sp->dir = t[r][0] == TRA ? trd[f] : 0;
                    if (f + 1 == t[r][1]) row++;
                }
            full_redraw = 1;
        }
        if (!strcmp(a, "newcity")) new_city_now(-1);
        if (!strcmp(a, "blittest")) dbg_blit_test = 1;
        if (!strncmp(a, "delset=", 7)) {                  /* debug: choose the set with this file name and delete it */
            int i = tileset_find(a + 7);
            char b[200];
            if (i >= 0) { dbg_del_pick = i; dbg_del_yes = 1; do_command(CMD_DELSET, win, NULL); dbg_del_yes = 0; }   /* the set in use stays in use unless it is this one */
            snprintf(b, sizeof b, "delset %s: %s, %d sets left, in use: %s", a + 7, i >= 0 ? status_msg : "no such set", tileset_count(), tileset_cur >= 0 ? tileset_name(tileset_cur) : "Micropolis");
            logmsg(b);
        }
        if (!strcmp(a, "scentest")) { dbg_scen_test = 1; scenario_window(win); dbg_scen_test = 0; }   /* debug: needs dump= before it */
        if (!strcmp(a, "newcitytest")) { dbg_newcity_test = 1; new_city_dialog(win); dbg_newcity_test = 0; }
        if (!strncmp(a, "coast=", 6)) { coast_freeze = atoi(a + 6); world_anim = 1; }   /* debug: show one surf step (with det) */
        if (!strcmp(a, "det")) { dbg_det = 1; DoAnimation = 0; world_anim = coast_freeze >= 0; ambient_on = 0; }
        if (!strncmp(a, "dump=", 5)) strncpy(dbg_dump, a + 5, sizeof dbg_dump - 1);
        if (!strcmp(a, "show=eval")) open_info_panel(P_EVAL);              /* debug: open a panel at start */
        if (!strcmp(a, "show=graph")) open_info_panel(P_GRAPH);
        if (!strcmp(a, "graph120")) graph_set_range(120);
        if (!strcmp(a, "settingstest")) { dbg_settings_test = 1; settings_window(win); dbg_settings_test = 0; }   /* debug: needs dump= before it */
        if (!strncmp(a, "settingslive=", 13)) { const char *c = strchr(a, ','); dbg_settings_out = c ? atoi(c + 1) : -1; dbg_settings_test = -atoi(a + 13); settings_window(win); dbg_settings_test = 0; }   /* debug: the window stays open N ticks (1/10 s), then Cancel */
        if (!strcmp(a, "show=budget")) DoBudgetFromMenu();
        if (!strcmp(a, "budgettest")) { dbg_budget_test = 1; DoBudgetFromMenu(); }   /* debug: needs dump= before it; the picture is taken in the main loop */
        if (!strcmp(a, "budgetstep")) { dbg_budget_test = 2; autoBudget = 0; }   /* debug: as budgettest=year, with - and + pressed */
        if (!strcmp(a, "budgettest=year")) { dbg_budget_test = 1; autoBudget = 0; }   /* debug: the same at the end of the year (Auto Budget off) */
        if (!strncmp(a, "miniclick=", 10)) { int qx = 0, qy = 0, tx, ty; sscanf(a + 10, "%d,%d", &qx, &qy);   /* debug: a click into the mini map */
            if (mini_hit(qx, qy, &tx, &ty)) { view_x = tx - VIEW_COLS / 2; view_y = ty - VIEW_ROWS / 2; clamp_view(); } }
        if (!strncmp(a, "at=", 3)) { int jx = 0, jy = 0; sscanf(a + 3, "%d,%d", &jx, &jy); view_x = jx; view_y = jy; clamp_view(); }   /* debug: scroll there, keep the speed */
        if (!strncmp(a, "speed=", 6)) set_level(atoi(a + 6));       /* debug: speed=0..4 as the keys (0 pause, 1 turtle ... 4 fast) */
        if (!strcmp(a, "show=map")) { open_info_panel(P_MAP); map_dirty = 1; }
        if (!strncmp(a, "notice=", 7)) { notice_show(atoi(a + 7)); notice_dirty = 1; }   /* debug */
    }
    int running = 1, frame = 0, title_tick = 0;
    sound_ui_ready = 1;
    after_load();                                      /* the city of the start: screen and window are open now */
    /* Simulation clock (0.8.20): like the original, sim_loop() runs on a fixed 40 Hz clock, here from the E clock of the
     * timer.device, independent of the display (50/60 Hz, graphics card) and of the CPU. Not every call computes a
     * simulation step: per level the share below gives 1.28 / 6.4 / 12.8 / 38.4 steps per second after the core's own brake
     * (every 5th call at "slow", every 3rd at "medium"), that is 10 min / 120 s / 60 s / 20 s per game year (768 steps).
     * The other calls only move the vehicles (MoveObjects), so they move smoothly at every speed. A machine that cannot
     * keep up runs as many calls per picture as fit into 60 ms of simulation time; the others wait for the next picture,
     * so a single expensive step (the big scans) costs nothing. Only when more than 0.3 s are left over does it drop the
     * rest: it then runs as fast as it can, and slow drawing (a slow graphics card) costs no simulation time. */
    static const int sim_share[5] = { 0, 64, 320, 384, 384 };   /* per 400: calls with a simulation step, by speed level */
    struct timerequest *ec_req = NULL; struct MsgPort *ec_port = CreateMsgPort(); ULONG ec_freq = 0, ec_acc = 0; int sim_acc = 0;
    unsigned long long ec_last = 0, obj_t = 0; int obj_acc = 0, sim_due = 0, tiles_due = 0, tile_acc = 0;   /* sim_due: calls the clock asked for that have not run yet */
    if (ec_port && (ec_req = (struct timerequest *)CreateIORequest(ec_port, sizeof(struct timerequest)))
        && !OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)ec_req, 0)) {
        struct EClockVal ev;
        mp_timer_base = ec_req->tr_node.io_Device;
        ec_freq = ReadEClock(&ev); ec_last = ((unsigned long long)ev.ev_hi << 32) | ev.ev_lo;
        { char b[60]; sprintf(b, "clock: E clock %lu Hz, 40 Hz simulation clock", (unsigned long)ec_freq); logmsg(b); }
    } else { if (ec_req) { DeleteIORequest((struct IORequest *)ec_req); ec_req = NULL; } logmsg("clock: no timer.device, one call per picture"); }
    while (running) {
        struct IntuiMessage *m;
        while ((m = (struct IntuiMessage *)GetMsg(idcmp_port))) {
            struct Window *mw = m->IDCMPWindow;
            int pi = panel_index(mw);                             /* which panel window, or -1 = the game window */
            struct IntuiMessage *gm = m;
            if (pi >= 0 && mw->FirstGadget && (pi == P_EVAL || pi == P_NOTICE || pi == P_GRAPH)) {     /* a window with GadTools gadgets: GadTools sees its messages first */
                gm = GT_FilterIMsg(m);
                if (!gm) { ReplyMsg((struct Message *)m); continue; }   /* GadTools' own (e.g. a button being pressed) */
            }
            ULONG cls = gm->Class;
            UWORD code = gm->Code;
            int mx = gm->MouseX, my = gm->MouseY;
            UWORD qual = gm->Qualifier;
            APTR iaddr = gm->IAddress;
            if (gm != m) GT_PostFilterIMsg(gm);
            ReplyMsg((struct Message *)m);
            if ((cls == IDCMP_GADGETUP || cls == IDCMP_GADGETDOWN) && pi == P_GRAPH) {      /* range, series or Close */
                if (graph_gadget(mw, (struct Gadget *)iaddr, code)) { panels[pi].close(); dirty = 1; }
                continue;
            }
            if (cls == IDCMP_GADGETUP) { if (pi >= 0) panels[pi].close(); dirty = 1; continue; }   /* the other gadgets: Close (evaluation), Continue (notice) */
            if (cls == IDCMP_GADGETDOWN) continue;
            if (dragging && mw != win) end_drag();                    /* a requester or window took the mouse while a road/rail/wire was being drawn */
            if (cls == IDCMP_MENUPICK) {
                while (code != MENUNULL && g_menu) {                 /* g_menu, not main's first strip: menus_rebuild() replaces it */
                    struct MenuItem *it = ItemAddress(g_menu, code);
                    int gen = menus_gen;
                    if (!it) break;
                    if (!do_command((int)(long)GTMENUITEM_USERDATA(it), win, it)) running = 0;
                    refresh_full = 1;                                    /* a requester may have covered the map while the city changed */
                    if (gen != menus_gen) break;                         /* the strip was rebuilt: it (and its NextSelect) is gone */
                    code = it->NextSelect;
                }
                dirty = 1;
                continue;
            }
            if (cls == IDCMP_CLOSEWINDOW) {                      /* close gadget of a panel window */
                if (pi >= 0) panels[pi].close();
                dirty = 1;
                continue;
            }
            if (cls == IDCMP_REFRESHWINDOW) {                    /* part of a window was uncovered: draw it again */
                BeginRefresh(mw);
                if (pi >= 0) panel_render(pi);
                else { full_redraw = 1; first_present = 1; toolbar_dirty = status_dirty = demand_dirty = 1; tb_label_only = 0; last_line1[0] = 0; render_frame(win); }
                EndRefresh(mw, TRUE);
                if (refresh_full && pi < 0) { refresh_full = 0; full_redraw = 1; dirty = 1; }
                if (pi < 0) { last_line1[0] = 0; toolbar_dirty = demand_dirty = 1; tb_label_only = 0; dirty = 1; }   /* drawing between Begin/EndRefresh only reaches the uncovered part: status line (city name after "Load City"), palette and demand once more in full */
                continue;
            }
            if (cls == IDCMP_RAWKEY) {
                int up = (code & IECODE_UP_PREFIX) != 0;
                if (KeymapBase) {                                   /* typed characters: tool shortcuts (b r p t x z) and cheat words, like the original */
                    struct InputEvent ie;
                    char kb[8];
                    memset(&ie, 0, sizeof ie);
                    ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = code & ~IECODE_UP_PREFIX; ie.ie_Qualifier = qual;
                    ie.ie_EventAddress = (APTR *)iaddr;
                    if (MapRawKey(&ie, (STRPTR)kb, sizeof kb, NULL) == 1 && (unsigned char)kb[0] >= 27 && (unsigned char)kb[0] < 127) {
                        if (!(qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND))) {
                            if (up) doKeyUp(&editor, kb[0]); else doKeyDown(&editor, kb[0]);
                        }
                    }
                }
                if (up && (code & ~IECODE_UP_PREFIX) == key_held) key_held = 0;   /* the scroll key is up again */
                if (up) continue;
                {   int kdx = 0, kdy = 0;                           /* cursor keys and W A S D: one tile at once, then faster while held */
                    switch (code) {
                    case 0x4c: case 0x11: kdy = -1; break;
                    case 0x4d: case 0x21: kdy = 1; break;
                    case 0x4e: case 0x22: kdx = 1; break;
                    case 0x4f: case 0x20: kdx = -1; break;
                    }
                    if (kdx || kdy) {
                        struct timeval tn; gettimeofday(&tn, NULL);
                        if (qual & IEQUALIFIER_REPEAT) { if (code == key_held) key_last = tn; continue; }   /* the system's key repeat: the main loop scrolls */
                        view_x += kdx; view_y += kdy; clamp_view();
                        key_held = code; key_dx = kdx; key_dy = kdy; key_t0 = key_last = tn; key_n = 0;
                        dirty = 1;                              /* draw the moved map now: the continue skips the dirty = 1 at the end of the loop */
                        continue;
                    }
                }
                { static int n; if (n < 25) { char b[40]; sprintf(b, "rawkey 0x%02x", (unsigned)code); logmsg(b); n++; } }
                switch (code) {
                case 0x7a: view_y -= 2; break;                            /* mouse wheel */
                case 0x7b: view_y += 2; break;
                case 0x37: if (!(qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND))) { map_visible = !map_visible; map_dirty = 1; } break;   /* M */
                case 0x5f: show_help(); break;                                       /* Help key */
                case 0x45: if (pi >= 0) panels[pi].close(); else if (ask_quit(win)) running = 0; break;   /* Esc: closes the active panel window, else quits */
                case 0x44: case 0x40: if (pi >= 0) panels[pi].close(); break;          /* Return, Space */
                case 0x0a: set_level(0); break;                          /* 0 pause, 1 turtle, 2 slow, 3 medium, 4 fast: */
                case 0x01: set_level(1); break;                          /* the order of the Speed menu and the buttons */
                case 0x02: set_level(2); break;                          /* (up to 0.8.19: 1 slow, 2 medium, 3 fast) */
                case 0x03: set_level(3); break;
                case 0x04: set_level(4); break;
                }
                clamp_view();
            } else if (pi >= 0) {
                /* mouse in a panel window: window coordinates -> the panel's own coordinates */
                struct panel *pn = &panels[pi];
                int ax = mx - mw->BorderLeft + pn->ox, ay = my - mw->BorderTop + pn->oy;
                mouse_x = -1; hover_x = -1;                        /* the mouse left the game window: no edge scrolling, no cursor */
                if (pi == P_MAP) {                                 /* click or drag in the overview map: scroll there */
                    int tx, ty;
                    if (cls == IDCMP_MOUSEBUTTONS && code == SELECTUP) map_drag = 0;
                    else if (((cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) || (cls == IDCMP_MOUSEMOVE && map_drag)) &&
                             map_hit(ax, ay, 1, 1, &tx, &ty)) {
                        view_x = tx - VIEW_COLS / 2; view_y = ty - VIEW_ROWS / 2; clamp_view();
                        map_drag = 1;
                    }
                } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN && pn->click) {
                    if (pn->click(ax, ay)) *pn->dirty = 1;           /* 0: the panel drew the change itself */
                }
            } else {
                /* mouse in the game window: window coordinates -> tile / world pixel */
                int inview = mx >= TB_W && my >= BAR_H;
                int wx = (view_x << 4) + (mx - TB_W), wy = (view_y << 4) + (my - BAR_H);
                mouse_x = mx; mouse_y = my;
                {   int th = tool_at(mx, my);
                    if (th != tool_hover) { tool_hover = th; if (!toolbar_dirty) tb_label_only = 1; toolbar_dirty = 1; }
                }
                if (inview) { hover_x = wx >> 4; hover_y = wy >> 4; } else hover_x = -1;
                {   int tx, ty, over;                                 /* the right button over the mini map switches its view, elsewhere it shows the menus */
                    over = !mini_drag && mini_hit(mx, my, &tx, &ty);
                    if (over != mini_rmb) {
                        mini_rmb = over;
                        Forbid();
                        if (over) win->Flags |= WFLG_RMBTRAP; else win->Flags &= ~WFLG_RMBTRAP;
                        Permit();
                    }
                    if (cls == IDCMP_MOUSEBUTTONS && code == MENUDOWN && over) mini_next_view();
                }
                {   int tx, ty;                                       /* the mini map: click or drag scrolls there */
                    if (cls == IDCMP_MOUSEBUTTONS && code == SELECTUP) mini_drag = 0;
                    else if (cls == IDCMP_MOUSEMOVE && mini_drag && !(qual & IEQUALIFIER_LEFTBUTTON)) mini_drag = 0;
                    else if (((cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) || (cls == IDCMP_MOUSEMOVE && mini_drag)) && !dragging &&
                             mini_hit(mx, my, &tx, &ty)) {
                        view_x = tx - VIEW_COLS / 2; view_y = ty - VIEW_ROWS / 2; clamp_view();
                        mini_drag = 1;
                    }
                }
                if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                    if ((mx < TB_W && my >= BAR_H) || btn_at(mx, my) >= 0) {
                        int i = tool_at(mx, my);
                        if (i >= 100) {                               /* small buttons: undo, redo, speed */
                            static const int cmd[NBTN] = { CMD_UNDO, CMD_REDO, CMD_PAUSE, CMD_TURTLE, CMD_SLOW, CMD_MEDIUM, CMD_FAST };
                            if (i - 100 < NBTN) do_command(cmd[i - 100], win, NULL);
                            dirty = 1;
                        } else if (i >= 0) {
                            static const char *const tool_sound[18] = { "res", "com", "ind", "fire", "query", "police", "wire", "bulldozer", "rail",
                                                                         "road", "chalk", "eraser", "stadium", "park", "seaport", "coal", "nuclear", "airport" };
                            editor.tool_state = i; toolbar_dirty = 1; tb_label_only = 0;
                            if (UserSoundOn && speak_tools && SimMetaSpeed && editor.tool_state >= 0 && editor.tool_state < 18) sound_play(tool_sound[editor.tool_state]);   /* like the original palette */
                        }
                    } else if (inview) {
                        if (editor.tool_state != queryState && editor.tool_state != chalkState && editor.tool_state != eraserState) undo_begin();   /* undo: remember the map before the stroke */
                        if (editor.tool_state == dozeState) dozer_sound();     /* also on bare ground, as in the original */
                        ToolDown(&editor, wx, wy);
                        if (editor.tool_state != queryState && editor.tool_state != chalkState && editor.tool_state != eraserState) tool_used = 1;
                        dragging = 1; drag_x = wx; drag_y = wy;
                    }
                } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTUP) {
                    if (dragging) { ToolUp(&editor, inview ? wx : drag_x, inview ? wy : drag_y); undo_commit(); dragging = 0; mini_month = -1; }   /* the mini map shows the stroke */
                } else if (cls == IDCMP_MOUSEMOVE && dragging && !(qual & IEQUALIFIER_LEFTBUTTON)) {
                    end_drag();                                          /* the button is up but we never saw it (it went up over another window) */
                } else if (cls == IDCMP_MOUSEMOVE && dragging && inview) {
                    ToolDrag(&editor, wx, wy); drag_x = wx; drag_y = wy;
                }
            }
            dirty = 1;
        }
        frame++;
        if (mini_view == 0 && mini_step()) {                             /* problems view: the marks blink twice a second; without problems a look every 2 s */
            struct timeval tn; long ms;
            gettimeofday(&tn, NULL);
            ms = (tn.tv_sec - mini_tick.tv_sec) * 1000L + (tn.tv_usec - mini_tick.tv_usec) / 1000;
            if (ms >= (mini_problems ? 500 : 2000) || ms < 0) {
                mini_tick = tn;
                mini_blink = mini_problems && !dbg_mini_steady ? !mini_blink : 1;
                mini_dirty = 1; mini_frame_only = 0; dirty = 1;
            }
        }
        if (dbg_minidrag && frame > 20) { mini_drag = 1; if (view_x < WORLD_X - VIEW_COLS) view_x++; if (view_y < WORLD_Y - VIEW_ROWS && frame % 2) view_y++; }
        if (view_x != mini_vx || view_y != mini_vy) {                    /* the view moved: the mini map's frame follows once it stands still */
            static int lx = -1, ly = -1;
            if (mini_drag) { if (!mini_dirty) mini_frame_only = 1; mini_dirty = 1; dirty = 1; }   /* dragging in the mini map: the frame follows the mouse at once */
            else if (view_x != lx || view_y != ly) { lx = view_x; ly = view_y; mini_still = 0; }
            else if (++mini_still >= 6) { mini_dirty = 1; dirty = 1; }
        }
        if (SimSpeed != 1) turtle = 0;                                    /* the core changed the speed (game event, loaded city) */
        if (speed_level() != menu_speed) { menu_speed = speed_level(); menu_sync(); toolbar_dirty = 1; tb_label_only = 0; dirty = 1; }      /* keys, game events and the menu: the check mark follows the speed */
        if (dbg_hoverwalk) { int th = (frame % 36) / 2; if (th < NTOOLS && th != tool_hover) { tool_hover = th; if (!toolbar_dirty) tb_label_only = 1; toolbar_dirty = 1; dirty = 1; } }
        {   int ex = 0, ey = 0;                                           /* edge scrolling: which way does the mouse push? */
            int under = 0;                                    /* the pointer is really over the game window, not in the menu bar and not under a panel window (#42) */
            {   int sx = win->MouseX, sy = win->MouseY + win->TopEdge;
                if (win->MouseX < 0 || win->MouseY < 0 || win->MouseX >= SCR_W || win->MouseY >= SCR_H) under = 1;
                for (int i = 0; i < NPANELS; i++) {
                    struct Window *pw = panels[i].win;
                    if (pw && sx >= pw->LeftEdge && sx < pw->LeftEdge + pw->Width && sy >= pw->TopEdge && sy < pw->TopEdge + pw->Height) under = 1;
                }
            }
            if (mouse_x >= 0 && !panning && !under) {
                if ((mouse_x >= TB_W && mouse_x < TB_W + 8) || mouse_x < 3) ex = -1;   /* left: the strip next to the palette or the very edge of the screen */
                else if (mouse_x >= SCR_W - 8) ex = 1;
                if (mouse_y >= 0 && mouse_y < BAR_H && mouse_x >= TB_W && btn_at(mouse_x, mouse_y) < 0) ey = -1;   /* top: the status bar, up to the screen title bar (#44), but not the first row of the map (#42); the dwell time keeps the way to the menu bar quiet */
                else if (mouse_y >= SCR_H - 8) ey = 1;
            }
            if (!ex && !ey) edge_on = 0;
            else {
                struct timeval tn; long ms;
                gettimeofday(&tn, NULL);
                if (!edge_on) { edge_on = 1; edge_t0 = tn; edge_n = 0; }
                ms = (long)(tn.tv_sec - edge_t0.tv_sec) * 1000L + (long)(tn.tv_usec - edge_t0.tv_usec) / 1000L;
                if (ms >= 300) {                                         /* a short dwell first: just passing over the edge does nothing; then faster the longer it stays (#42) */
                    int step = scroll_accel(ms, &edge_n);
                    if (step) { view_x += ex * step; view_y += ey * step; clamp_view(); dirty = 1; }
                }
            }
        }
        if (key_held) {                                                 /* a scroll key held down */
            struct timeval tn; long ms, quiet;
            gettimeofday(&tn, NULL);
            ms = (long)(tn.tv_sec - key_t0.tv_sec) * 1000L + (long)(tn.tv_usec - key_t0.tv_usec) / 1000L;
            quiet = (long)(tn.tv_sec - key_last.tv_sec) * 1000L + (long)(tn.tv_usec - key_last.tv_usec) / 1000L;
            if (ms > 1500 && quiet > 1200) key_held = 0;                /* no key repeat for over a second: the key-up got lost (a requester, another window) */
            else { int step = scroll_accel(ms, &key_n); if (step) { view_x += key_dx * step; view_y += key_dy * step; clamp_view(); dirty = 1; } }
        }
        sound_poll();
        if (anim_hold > 0) anim_hold--;
        else if (world_anim && coast_seen) {                           /* surf: next step every 145 ms (only while shore is on the screen) */
            struct timeval tn; int st;
            gettimeofday(&tn, NULL);
            st = coast_freeze >= 0 ? coast_freeze : (int)((((unsigned long)tn.tv_sec & 0xFFFF) * 1000UL + (unsigned long)(tn.tv_usec / 1000)) / (anim_slow ? 380 : 190));   /* small enough for 32 bit longs and never negative (the old product overflowed on the Amiga) */
            if (st != coast_tick) { coast_tick = st; dirty = 1; }
        }
        { static int amb_frame, amb_speed = -1; if ((++amb_frame & 31) == 0 || amb_frame == 1 || amb_speed != SimMetaSpeed) { amb_speed = SimMetaSpeed; ambient_update(); } ambient_tick(); }   /* a change of speed acts at once (Pause: fade out) */
        guide_poll();
        if (ShakeNow > 0 && shake_frames == 0) { shake_frames = 50; shake_bx = view_x; shake_by = view_y; }
        if (shake_frames > 0) {
            shake_frames--;
            if (shake_frames == 0) { view_x = shake_bx; view_y = shake_by; ShakeNow = 0; }
            else { view_x = shake_bx + (rand() % 3) - 1; view_y = shake_by + (rand() % 3) - 1; }
            clamp_view(); dirty = 1;
        }
        if (debug_show && notice_visible && !dbg_about) notice_close();
        if (dbg_scroll > 0 && (frame & 3) == 0) {
            static struct timeval ts; static int steps;
            if (!steps) gettimeofday(&ts, NULL);
            steps++; view_x += dbg_scroll_dir; if (dbg_scroll & 1) view_y += dbg_scroll_dir; dbg_scroll--; clamp_view(); dirty = 1;
            if (!dbg_scroll) {                                  /* debug: how long did the scroll test take? */
                struct timeval te; char b[200]; gettimeofday(&te, NULL);
                sprintf(b, "scroll test: %d steps in %ld ms (%d loops); per step: picture %ld us, of that blit on the card %ld us, frame buffer copy %ld us", steps, (long)((te.tv_sec - ts.tv_sec) * 1000 + (te.tv_usec - ts.tv_usec) / 1000), frame,
                        scroll_n ? scroll_us[2] / scroll_n : 0, scroll_n ? scroll_us[0] / scroll_n : 0, scroll_n ? scroll_us[1] / scroll_n : 0);
                logmsg(b);
                if (dbg_scrollcheck) dbg_scrollcheck = 2;          /* after this picture */
            }
        }
        {   int calls;
            if (ec_freq) {
                struct EClockVal ev; unsigned long long now; ULONG n;
                ReadEClock(&ev); now = ((unsigned long long)ev.ev_hi << 32) | ev.ev_lo;
                ec_acc += (ULONG)(now - ec_last) * 40UL; ec_last = now;   /* E clock ticks x 40: one call per ec_freq */
                n = ec_acc / ec_freq; ec_acc -= n * ec_freq;
                sim_due += (int)(n > 40 ? 40 : n);
                if (sim_due > 12) sim_due = 12;                           /* more than 0.3 s behind: the CPU cannot keep up, drop the rest */
            } else sim_due = 1;                                           /* without a timer.device: one call per picture */
            if (!SimSpeed) { sim_due = 0; sim_acc = 0; }
            calls = sim_due;
            long pass_us = 0; int ran = 0;
            for (int c = 0; c < calls; c++) {
                struct timeval t0, t1; int step;
                if (pass_us > 60000) break;                             /* 60 ms of simulation in this picture: the rest waits for the next one */
                sim_due--;
                sim_acc += sim_share[speed_level()];
                step = sim_acc >= 400; if (step) sim_acc -= 400;
                gettimeofday(&t0, NULL);
                if (step) {
                    SimFrame();                                     /* sim_loop() of the core, with the vehicles on their own clock */
                    if (debug_log) {                                /* DEBUG: which steps take long (they stop the picture meanwhile) */
                        struct timeval te; long us;
                        gettimeofday(&te, NULL);
                        us = (long)(te.tv_sec - t0.tv_sec) * 1000000L + (long)(te.tv_usec - t0.tv_usec);
                        if (us > 80000) { char b[80]; sprintf(b, "long step: %ld ms, phase %d, cycle %d", us / 1000, (int)(Fcycle & 15), (int)Scycle); logmsg_t(b); }
                    }
                }
                tile_acc += TILE_HZ;
                if (tile_acc >= 40) {                                       /* the animated tiles step on their own clock */
                    unsigned long now_ms = (unsigned long)t0.tv_sec * 1000UL + (unsigned long)(t0.tv_usec / 1000);
                    tile_acc -= 40;
                    if (now_ms - tile_last_ms >= (unsigned long)(frame_us / 500)) { tiles_due = 1; tile_last_ms = now_ms; }   /* gap >= 2 x picture time */
                }
                obj_acc += OBJ_HZ;
                if (obj_acc >= 40) {
                    obj_acc -= 40;
                    glide_before(); MoveObjects(); glide_after();
                    if (ec_freq) { struct EClockVal ev; ReadEClock(&ev); obj_t = ((unsigned long long)ev.ev_hi << 32) | ev.ev_lo; }
                }
                sim_loops++;
                sim_update();
                ran = 1;
                gettimeofday(&t1, NULL);
                pass_us += (long)(t1.tv_sec - t0.tv_sec) * 1000000L + (long)(t1.tv_usec - t0.tv_usec);
                stats.sim_us += (long)(t1.tv_sec - t0.tv_sec) * 1000000L + (long)(t1.tv_usec - t0.tv_usec);
                stats.sim_steps++;
                dirty = 1;
            }
            if (ran) { TilesAnimated = !tiles_due; tiles_due = 0; }      /* sim_update() asks for an animation step after every call: only on the vehicle clock */
            if (budget_pending) { budget_window(win); dirty = 1; }      /* the core asked for the budget (it has paused itself) */
            if (ec_freq && SimSpeed && n_glide) {                       /* vehicles: part of the way to their current position */
                struct EClockVal ev; unsigned long long now; int f;
                ReadEClock(&ev); now = ((unsigned long long)ev.ev_hi << 32) | ev.ev_lo;
                f = (int)(((now - obj_t) * OBJ_HZ * 256) / ec_freq);
                if (f > 256) f = 256;
                if (f != glide_frac) { glide_frac = f; dirty = 1; }
            } else glide_frac = 256;
        }
        if (dirty) {
            static int first = 1, nframes; if (first) { logmsg("first frame"); first = 0; log_startup = 0; }
            if (dbg_blit_test && ++nframes == 3) { blit_test(win); dbg_blit_test = 0; }   /* after the picture is on the screen */
            if (!TilesAnimated) { if (DoAnimation) animateTiles(); TilesAnimated = 1; }
            {   long n0 = scroll_n; ULONG t0 = ec_now();
                struct timeval fa, fb;
                gettimeofday(&fa, NULL);
                render_frame(win);
                gettimeofday(&fb, NULL);
                frame_us = (long)(fb.tv_sec - fa.tv_sec) * 1000000L + (long)(fb.tv_usec - fa.tv_usec);
                if (scroll_n != n0) scroll_us[2] += ec_us(t0); }      /* DEBUG scroll test: the whole picture of a scroll step */
            dirty = 0;
        }
        if ((title_tick & 7) == 0) { static char last_clk[8]; char clk[8]; clock_hhmm(clk); if (strcmp(clk, last_clk)) { strcpy(last_clk, clk); dirty = 1; } }   /* the status line shows the time: redraw when the minute changes */
        if ((++title_tick & 7) == 0 || title_now) {                       /* the screen title bar shows the city's numbers */
            char t[120];
            long pop = DoInitialEval && load_pop >= 0 ? load_pop : (long)CityPop;   /* just loaded: the evaluation is still to come */
            title_now = 0;
            if (turtle && SimSpeed == 1) sprintf(t, "Micropolis %s   %s   %s   %s %ld   %s", VERSION, status_date, status_funds, T("Pop"), pop, T("Turtle"));
            else if (SimSpeed) sprintf(t, "Micropolis %s   %s   %s   %s %ld   %s %d", VERSION, status_date, status_funds, T("Pop"), pop, T("Speed"), (int)SimSpeed);
            else sprintf(t, "Micropolis %s   %s   %s   %s %ld   %s", VERSION, status_date, status_funds, T("Pop"), pop, T("Pause"));   /* short: the depth gadget covers the end of the bar at 640 pixels */
            set_screen_title(t);
        }
        sync_panels();
        if (menu_sync_pending) { menu_sync_pending = 0; menu_sync(); }
        if (start_pending && !dirty) {                                    /* the first picture is on the screen: ask what to start with */
            start_pending = 0;
            start_choice(win);
            full_redraw = 1; dirty = 1; refresh_full = 1;
        }
        if (dbg_quit_loops && title_tick > dbg_quit_loops) running = 0;
        if (dbg_load_loops && title_tick > dbg_load_loops) { dbg_load_loops = 0; logmsg_t("test: load"); load_city_file(dbg_load_path); }
        if (dbg_scrollcheck == 2 && (CyberGfxBase || planar)) {                       /* test: is the scrolled picture the same as a full redraw? */
            int w = VIEW_COLS * 16, h = VIEW_ROWS * 16; long diff = 0, i;
            UBYTE *a = AllocVec(w * h, MEMF_ANY | MEMF_CLEAR), *b2 = AllocVec(w * h, MEMF_ANY | MEMF_CLEAR);
            dbg_scrollcheck = 0;
            if (a && b2) {
                char b[120];
                struct Screen *sc = win->WScreen;
                ULONG ra, rb;
                int sx0 = win->LeftEdge + TB_W, sy0 = win->TopEdge + BAR_H;     /* read from the screen's own rast port: the window's gives nothing */
                struct RenderInfo ria, rib;
                ria.Memory = a; rib.Memory = b2; ria.BytesPerRow = rib.BytesPerRow = (WORD)w; ria.pad = rib.pad = 0; ria.RGBFormat = rib.RGBFormat = RGBFB_CLUT;
                WaitBlit();
                if (planar) read_planar(sc, a, sx0, sy0, w, h);
                else if (P96Base) p96ReadPixelArray(&ria, 0, 0, &sc->RastPort, sx0, sy0, w, h);   /* Picasso96: reads the card's memory; cgx ReadPixelArray gave only zeros here */
                else ReadPixelArray(a, 0, 0, w, &sc->RastPort, sx0, sy0, w, h, RECTFMT_LUT8);
                if (planar) {                                              /* chipset: does the screen show what the frame buffer holds? (checks c2p.h) */
                    long bad = 0;
                    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                        UBYTE want = fb[(BAR_H + y) * SCR_W + TB_W + x];
                        if (planar16) want = lut16[want];
                        bad += a[(long)y * w + x] != want;
                    }
                    sprintf(b, "scroll check: chipset screen against the frame buffer: %ld of %ld pixels differ", bad, (long)w * h); logmsg(b);
                }
                full_redraw = 1; render_frame(win); WaitBlit();
                if (planar) read_planar(sc, b2, sx0, sy0, w, h);
                else if (P96Base) p96ReadPixelArray(&rib, 0, 0, &sc->RastPort, sx0, sy0, w, h);
                else ReadPixelArray(b2, 0, 0, w, &sc->RastPort, sx0, sy0, w, h, RECTFMT_LUT8);
                ra = rb = 0; for (i = 0; i < (long)w * h; i++) { ra += a[i] != 0; rb += b2[i] != 0; }   /* a picture of only pen 0 means nothing was read */
                sprintf(b, "scroll check: %lu and %lu of %ld pixels are not pen 0 (%s)", (unsigned long)ra, (unsigned long)rb, (long)w * h, planar ? "ReadPixelArray8" : P96Base ? "p96ReadPixelArray" : "ReadPixelArray"); logmsg(b);
                {   int x0 = w, y0 = h, x1 = -1, y1 = -1;
                    for (i = 0; i < (long)w * h; i++) if (a[i] != b2[i]) {
                        int x = (int)(i % w), y = (int)(i / w);
                        diff++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
                    sprintf(b, "scroll check: %ld of %ld pixels differ from a full redraw (view x %d..%d, y %d..%d)", diff, (long)w * h, x0, x1, y0, y1); }
                logmsg(b);
                {   /* which cells, and both pictures as raw files (8 bit pens, width w) for a look on another machine */
                    int shown_cells = 0;
                    for (int r = 0; r < VIEW_ROWS && shown_cells < 40; r++)
                        for (int c = 0; c < VIEW_COLS && shown_cells < 40; c++) {
                            int n = 0, spr = 0;
                            for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { long k = (long)(r * 16 + y) * w + c * 16 + x; n += a[k] != b2[k]; }
                            if (!n) continue;
                            for (int i2 = 0; i2 < n_prev_spr; i2++) {
                                struct rect *q = &prev_spr[i2];
                                int cx0 = TB_W + c * 16, cy0 = BAR_H + r * 16;
                                if (q->x1 >= cx0 && q->x0 < cx0 + 16 && q->y1 >= cy0 && q->y0 < cy0 + 16) spr = 1;
                            }
                            sprintf(b, "scroll check: cell %d,%d (map %d,%d): %d pixels, tile %d%s", c, r, view_x + c, view_y + r, n, shown[r][c], spr ? ", under a sprite" : "");
                            logmsg(b); shown_cells++;
                        }
                    {   BPTR f = Open((CONST_STRPTR)"PROGDIR:scroll_a.raw", MODE_NEWFILE); if (f) { Write(f, a, w * h); Close(f); }
                        f = Open((CONST_STRPTR)"PROGDIR:scroll_b.raw", MODE_NEWFILE); if (f) { Write(f, b2, w * h); Close(f); }
                        sprintf(b, "scroll check: wrote scroll_a.raw (scrolled) and scroll_b.raw (full redraw), %dx%d", w, h); logmsg(b); }
                }
            }
            if (a) FreeVec(a);
            if (b2) FreeVec(b2);
        }
        {   /* Wait for the next vertical blank only when this pass was quicker than one video frame. When the vertical blank
             * has already gone by (a busy pass: render, blit and simulation together), WaitTOF would wait for the one after it
             * and round every pass up to two frames (40 ms on PAL), so go on at once - but never twice in a row: a loop that
             * never waits never gives the CPU away, and tasks of lower priority starve (on a 68030 every pass is longer than a
             * frame; the game stopped writing its log in FS-UAE). Never more than one pass per frame. Since 0.8.20 the game
             * speed comes from the timer.device, so this only gives more pictures per second, not a faster game. */
            static struct timeval last_tof;
            static long frame_us;
            static int skipped;
            struct timeval t;
            long since;
            if (!frame_us) frame_us = (GfxBase->DisplayFlags & PAL) ? 20000L : 16667L;
            gettimeofday(&t, NULL);
            since = (long)(t.tv_sec - last_tof.tv_sec) * 1000000L + (long)(t.tv_usec - last_tof.tv_usec);
            stats.loops++;
            if (dbg_vbl_always || skipped || (since >= 0 && since < frame_us)) { WaitTOF(); gettimeofday(&last_tof, NULL); skipped = 0; }
            else { stats.no_wait++; last_tof = t; skipped = 1; }
        }
        gettimeofday(&now_time, NULL);
        flagBlink = dbg_det ? -1 : (now_time.tv_usec < 500000) ? 1 : -1;
    }
    if (ec_req) { CloseDevice((struct IORequest *)ec_req); DeleteIORequest((struct IORequest *)ec_req); }
    if (ec_port) DeleteMsgPort(ec_port);
    if (dbg_shot) screen_shot("screen");                    /* test option shot: the real screen (16 colours on ECS) next to the dump */
    if (dbg_dump[0]) {                                      /* test support: the exact picture (fb, panel scratch, palette), see tools/test */
        FILE *df = fopen(dbg_dump, "wb");
        if (df) {
            UWORD hdr[6] = { 0x4d50, (UWORD)SCR_W, (UWORD)SCR_H, (UWORD)SCRATCH_STRIDE, (UWORD)MAX_H, 0 };
            fwrite(hdr, 2, 6, df);
            fwrite(fb, 1, (size_t)SCR_W * SCR_H, df);
            fwrite(scratch, 1, (size_t)SCRATCH_STRIDE * MAX_H, df);
            fwrite(palette, 1, 768, df);
            fclose(df);
        }
    }
    rc = 0;
out:
    sound_exit();
    logmsg("cleanup");
    for (int i = 0; i < NPANELS; i++) panel_close(i);
    if (rc == 0 && !test_mode) {                                  /* remember options and window positions (the speed is in the city file) */
        for (int o = 0; o < N_OPT; o++) pref_opt[o] = opt_get(o);
        prefs_save();
    }
    if (win) close_window_safely(win);
    main_window_ptr = NULL;
    if (g_menu) FreeMenus(g_menu);                               /* the strip of menus_rebuild() or main's own */
    if (menu_vi) FreeVisualInfo(menu_vi);
    if (vi) FreeVisualInfo(vi);
    if (idcmp_port) DeleteMsgPort(idcmp_port);
    logmsg("window closed");
    if (atlas) { WaitBlit(); FreeBitMap(atlas); atlas = NULL; }
    if (scr) CloseScreen(scr);
    logmsg("screen closed");
    if (P96Base) { CloseLibrary(P96Base); P96Base = NULL; }
    if (fb) FreeVec(fb);
    if (scratch) FreeVec(scratch);
    free_assets();                                                /* up to 0.8.18 these about 475 KB stayed allocated after quitting */
    if (CyberGfxBase) CloseLibrary(CyberGfxBase);
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (AslBase) CloseLibrary(AslBase);
    if (IconBase) CloseLibrary(IconBase);
    if (guide_handle) { CloseAmigaGuide(guide_handle); guide_handle = NULL; }
    if (AmigaGuideBase) CloseLibrary(AmigaGuideBase);
    if (KeymapBase) CloseLibrary(KeymapBase);
    l10n_exit();
    logmsg("cleanup done");
    return rc;
}

static void at_exit_log(void) { app_log("atexit handler"); }
static void __attribute__((destructor)) dtor_log(void) { app_log("destructor"); }

int main(int argc, char **argv)
{
    atexit(at_exit_log);
    int rc = run_with_stack(real_main, argc, argv, BIG_STACK);
    app_log("main() is returning");
    return rc;
}
