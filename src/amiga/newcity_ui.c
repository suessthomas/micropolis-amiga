/* The "New City" window: a GadTools window with the name of the city, the difficulty, a preview of the terrain and
 * the terrain settings (trees, lakes, rivers, island) with "New terrain", which makes a map with them, and "Use this map".
 * The preview is made with the generator of the core (GenerateMap(seed) is deterministic for a seed and the settings);
 * the map of the running city is kept meanwhile and put back, so the game windows behind stay as they were.
 * Taking the map is the caller's job: newcity_apply_terrain() and GenerateSomeCity(seed) give the same map again. */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
#include <stdio.h>
#include <string.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/gadgetclass.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include "l10n.h"
#include "mapview.h"
#include "newcity_ui.h"

int GenerateMap(int r);
int Rand16(void);

/* the presets of the terrain settings; index 0 = random, as the original generator does it (-1) */
static const int preset_val[NC_SETTINGS][5] = {
    { -1, 0, 15, 70, 180 },          /* trees: TreeLevel, number of tree areas = level + 3, their size grows with the level */
    { -1, 0, 4, 10, 18 },            /* lakes: LakeLevel, number of lakes = level / 2 (random: 0..9) */
    { -1, 0, 10, 90 },               /* rivers: CurveLevel, 0 = no river; small = straight, 90 = as winding as at random */
    { -1, 0, 1 },                    /* island: CreateIsland, -1 = one map in ten */
};
static const int preset_n[NC_SETTINGS] = { 5, 5, 4, 3 };
static const char *const lab_amount[] = { N_("Random"), N_("None"), N_("Few"), N_("Normal"), N_("Many") };
static const char *const lab_rivers[] = { N_("Random"), N_("None"), N_("Slightly winding"), N_("Strongly winding") };
static const char *const lab_island[] = { N_("Random (1 in 10)"), N_("Never"), N_("Always") };
static const char *const *const lab_setting[NC_SETTINGS] = { lab_amount, lab_amount, lab_rivers, lab_island };
static const char *const name_setting[NC_SETTINGS] = { N_("Trees:"), N_("Lakes:"), N_("Rivers:"), N_("Island:") };
static const char *const lab_level[] = { N_("Easy ($20,000 start)"), N_("Medium ($10,000 start)"), N_("Hard ($5,000 start)") };

int newcity_presets(int setting) { return setting >= 0 && setting < NC_SETTINGS ? preset_n[setting] : 0; }

void newcity_apply_terrain(const int terrain[NC_SETTINGS])
{
    int v[NC_SETTINGS];
    for (int k = 0; k < NC_SETTINGS; k++) v[k] = terrain[k] >= 0 && terrain[k] < preset_n[k] ? preset_val[k][terrain[k]] : -1;
    TreeLevel = v[0]; LakeLevel = v[1]; CurveLevel = v[2]; CreateIsland = v[3];
}

unsigned long newcity_map_sum(void)
{
    unsigned long s = 0;
    for (int x = 0; x < WORLD_X; x++) for (int y = 0; y < WORLD_Y; y++) s = s * 31 + (unsigned short)Map[x][y];
    return s;
}

/* ---- layout helpers ---- */
static struct RastPort *lay_rp;                                  /* the screen's rastport: text widths in the screen font */
static int tlen(const char *s) { return TextLength(lay_rp, (STRPTR)s, strlen(s)); }

static void busy(struct Window *w, int on)
{
    if (IntuitionBase->LibNode.lib_Version >= 39) SetWindowPointer(w, WA_BusyPointer, on, TAG_DONE);
}

/* a window of our own (not the shared port): GadTools messages through GT_GetIMsg */
static struct Window *open_dialog(struct Window *parent, const char *title, int iw, int ih, struct Gadget *gl, int x, int y)
{
    struct Screen *s = parent->WScreen;
    int ww = iw + s->WBorLeft + s->WBorRight, wh = ih + s->WBorTop + s->Font->ta_YSize + 1 + s->WBorBottom;
    if (x < 0) x = (s->Width - ww) / 2;
    if (y < 0) y = (s->Height - wh) / 2;
    if (x + ww > s->Width) x = s->Width - ww;
    if (y + wh > s->Height) y = s->Height - wh;
    if (x < 0) x = 0;
    if (y < s->BarHeight + 1) y = s->BarHeight + 1;
    return OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, x, WA_Top, y, WA_InnerWidth, iw, WA_InnerHeight, ih,
                          WA_Title, (ULONG)title, WA_Gadgets, (ULONG)gl,
                          WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE,
                          WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_VANILLAKEY | BUTTONIDCMP | STRINGIDCMP | MXIDCMP | CYCLEIDCMP | LISTVIEWIDCMP | SLIDERIDCMP,
                          TAG_DONE);
}

/* pen 0 is black on the game screen (Intuition clears a window with it): paint the inside in the background pen
 * (grey, as on the Workbench) and draw the gadgets again on top */
static void fill_bg(struct Window *w, struct DrawInfo *dri)
{
    struct RastPort *rp = w->RPort;
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, w->BorderLeft, w->BorderTop, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
    RefreshGList(w->FirstGadget, w, NULL, -1);
    GT_RefreshWindow(w, NULL);
}

static void text_at(struct Window *w, struct DrawInfo *dri, int x, int y, const char *s)   /* y = top of the text */
{
    struct RastPort *rp = w->RPort;
    SetAPen(rp, dri->dri_Pens[TEXTPEN]); SetDrMd(rp, JAM1);
    Move(rp, x, y + rp->TxBaseline);
    Text(rp, (STRPTR)s, strlen(s));
}

/* ---- the New City window ---- */
enum { G_NAME = 1, G_LEVEL, G_NEW, G_TAKE, G_CANCEL, G_SET = 10 };   /* G_SET + k: terrain setting k */

static UBYTE *pv_buf;                                            /* the preview: px pixels per tile, pens of the game palette */
static short *saved_map;

static void make_preview(struct newcity *nc, int px)
{
    for (int x = 0; x < WORLD_X; x++) memcpy(saved_map + x * WORLD_Y, Map[x], WORLD_Y * sizeof(short));
    memcpy(nc->map_terrain, nc->terrain, sizeof nc->map_terrain);
    newcity_apply_terrain(nc->map_terrain);
    GenerateMap(nc->seed);
    nc->sum = newcity_map_sum();
    map_preview(pv_buf, WORLD_X * px, px);
    for (int x = 0; x < WORLD_X; x++) memcpy(Map[x], saved_map + x * WORLD_Y, WORLD_Y * sizeof(short));
}

int newcity_dialog(struct Window *parent, struct newcity *nc, const struct newcity_hooks *h)
{
    struct Screen *s = parent->WScreen;
    APTR vi = GetVisualInfoA(s, NULL);
    struct DrawInfo *dri = GetScreenDrawInfo(s);
    struct Gadget *gl = NULL, *g, *g_name = NULL;
    struct NewGadget ng;
    struct Window *w = NULL;
    const char *mx_labels[4], *labels[NC_SETTINGS][6];
    int done = -1, px = 2;
    int fh = s->Font->ta_YSize, bh = fh + 6;
    int bl = s->WBorLeft, bt = s->WBorTop + fh + 1;
    lay_rp = &s->RastPort;
    pv_buf = AllocVec(WORLD_X * 2 * WORLD_Y * 2, MEMF_ANY);
    saved_map = AllocVec(WORLD_X * WORLD_Y * sizeof(short), MEMF_ANY);
    if (!vi || !dri || !pv_buf || !saved_map) goto out;

    /* layout: on the left the name, the difficulty, the four terrain settings and "New terrain" below them; the preview
     * on the right; "Use this map" and "Cancel" along the bottom */
    const char *l_name = T("Name:"), *l_level = T("Difficulty:");
    int lw = tlen(l_name), colw = 0, mxw = tlen(l_level), pitch = (fh > 9 ? fh : 9) + 3;
    for (int i = 0; i < 3; i++) { mx_labels[i] = T(lab_level[i]); if (17 + 8 + tlen(mx_labels[i]) > mxw) mxw = 17 + 8 + tlen(mx_labels[i]); }   /* radio buttons are 17 px wide */
    mx_labels[3] = NULL;
    for (int k = 0; k < NC_SETTINGS; k++) {
        if (tlen(T(name_setting[k])) > lw) lw = tlen(T(name_setting[k]));
        for (int i = 0; i < preset_n[k]; i++) { labels[k][i] = T(lab_setting[k][i]); if (tlen(labels[k][i]) + 36 > colw) colw = tlen(labels[k][i]) + 36; }   /* + the cycle symbol */
        labels[k][preset_n[k]] = NULL;
    }
    int gx = 12 + lw + 8, neww = tlen(T("New terrain")) + 24;
    if (colw < 140) colw = 140;
    if (colw < neww) colw = neww;
    int leftw = gx + colw > 12 + mxw ? gx + colw : 12 + mxw;     /* "Difficulty:" stands above its radio buttons, both from the left edge */
    int pvx = leftw + 16, iw = pvx + WORLD_X * px + 4 + 12;
    if (iw + s->WBorLeft + s->WBorRight > s->Width) { px = 1; iw = pvx + WORLD_X + 4 + 12; }   /* a big font: a smaller preview */
    int pvw = WORLD_X * px + 4, pvh = WORLD_Y * px + 4, pvy = 8;
    int y_name = 8, y_level = y_name + bh + 8, y_mx = y_level + fh + 4, y_set = y_mx + 3 * pitch + 6, y_new = y_set + NC_SETTINGS * (bh + 3) + 5;
    int y_bot = pvy + pvh;
    if (y_new + bh > y_bot) y_bot = y_new + bh;
    y_bot += 10;
    int takew = tlen(T("Use this map")) + 24, cnw = tlen(T("Cancel")) + 24;
    if (cnw < 80) cnw = 80;
    if (iw < takew + cnw + 36) iw = takew + cnw + 36;
    int ih = y_bot + bh + 8;

    g = CreateContext(&gl);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = vi; ng.ng_TextAttr = s->Font;
    ng.ng_LeftEdge = bl + gx; ng.ng_TopEdge = bt + y_name; ng.ng_Width = colw; ng.ng_Height = bh;
    ng.ng_GadgetText = (UBYTE *)l_name; ng.ng_Flags = PLACETEXT_LEFT; ng.ng_GadgetID = G_NAME;
    g = g_name = CreateGadget(STRING_KIND, g, &ng, GTST_String, (ULONG)nc->name, GTST_MaxChars, NC_NAME_LEN - 1, TAG_DONE);
    ng.ng_LeftEdge = bl + 12; ng.ng_TopEdge = bt + y_mx; ng.ng_Width = 17; ng.ng_Height = 9;
    ng.ng_GadgetText = NULL; ng.ng_Flags = PLACETEXT_RIGHT; ng.ng_GadgetID = G_LEVEL;
    g = CreateGadget(MX_KIND, g, &ng, GTMX_Labels, (ULONG)mx_labels, GTMX_Active, nc->level, GTMX_Spacing, pitch - 9, TAG_DONE);
    for (int k = 0; k < NC_SETTINGS; k++) {
        ng.ng_LeftEdge = bl + gx; ng.ng_TopEdge = bt + y_set + k * (bh + 3); ng.ng_Width = colw; ng.ng_Height = bh;
        ng.ng_GadgetText = (UBYTE *)T(name_setting[k]); ng.ng_Flags = PLACETEXT_LEFT; ng.ng_GadgetID = G_SET + k;
        g = CreateGadget(CYCLE_KIND, g, &ng, GTCY_Labels, (ULONG)labels[k], GTCY_Active, nc->terrain[k], TAG_DONE);
    }
    ng.ng_TopEdge = bt + y_new; ng.ng_Height = bh; ng.ng_Flags = PLACETEXT_IN;
    ng.ng_LeftEdge = bl + gx; ng.ng_Width = neww; ng.ng_GadgetText = (UBYTE *)T("New terrain"); ng.ng_GadgetID = G_NEW;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    ng.ng_TopEdge = bt + y_bot;
    ng.ng_LeftEdge = bl + 12; ng.ng_Width = takew; ng.ng_GadgetText = (UBYTE *)T("Use this map"); ng.ng_GadgetID = G_TAKE;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    ng.ng_LeftEdge = bl + iw - 12 - cnw; ng.ng_Width = cnw; ng.ng_GadgetText = (UBYTE *)T("Cancel"); ng.ng_GadgetID = G_CANCEL;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    if (!g) goto out;

    w = open_dialog(parent, T("New City"), iw, ih, gl, -1, -1);
    if (!w) goto out;
    fill_bg(w, dri);
    text_at(w, dri, bl + 12, bt + y_level, l_level);
    DrawBevelBox(w->RPort, bl + pvx, bt + pvy, pvw, pvh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    busy(w, 1);
    make_preview(nc, px);
    busy(w, 0);
    h->blit(pv_buf, WORLD_X * px, w->RPort, bl + pvx + 2, bt + pvy + 2, WORLD_X * px, WORLD_Y * px);
    if (h->test_shot) { h->test_shot("newcity"); done = 1; }   /* test: a picture, then take the map */
    else ActivateGadget(g_name, w, NULL);                        /* type the name at once */

    while (done < 0) {
        struct IntuiMessage *m;
        int regen = 0;
        while (done < 0 && (m = GT_GetIMsg(w->UserPort))) {
            ULONG cl = m->Class; UWORD code = m->Code; struct Gadget *mg = (struct Gadget *)m->IAddress;
            if (cl == IDCMP_REFRESHWINDOW) {                     /* smart refresh: only after the window was resized, but to be safe */
                GT_BeginRefresh(w);
                GT_EndRefresh(w, TRUE);
                fill_bg(w, dri);
                text_at(w, dri, bl + 12, bt + y_level, l_level);
                DrawBevelBox(w->RPort, bl + pvx, bt + pvy, pvw, pvh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
                h->blit(pv_buf, WORLD_X * px, w->RPort, bl + pvx + 2, bt + pvy + 2, WORLD_X * px, WORLD_Y * px);
            }
            GT_ReplyIMsg(m);
            if (cl == IDCMP_CLOSEWINDOW) done = 0;
            else if (cl == IDCMP_VANILLAKEY) { if (code == 27) done = 0; else if (code == 13) done = 1; }
            else if (cl == IDCMP_GADGETDOWN && mg->GadgetID == G_LEVEL) nc->level = code;
            else if (cl == IDCMP_GADGETUP && mg->GadgetID >= G_SET && mg->GadgetID < G_SET + NC_SETTINGS) nc->terrain[mg->GadgetID - G_SET] = code;   /* used by the next "New terrain" */
            else if (cl == IDCMP_GADGETUP) {
                switch (mg->GadgetID) {
                case G_NEW: nc->seed = Rand16(); regen = 1; break;
                case G_TAKE: done = 1; break;
                case G_CANCEL: done = 0; break;
                }
            }
        }
        if (regen && done < 0) {
            busy(w, 1);
            make_preview(nc, px);
            busy(w, 0);
            h->blit(pv_buf, WORLD_X * px, w->RPort, bl + pvx + 2, bt + pvy + 2, WORLD_X * px, WORLD_Y * px);
        }
        if (done >= 0) break;
        h->refresh();
        Wait((1UL << w->UserPort->mp_SigBit) | h->shared_sigs);
    }
    if (done == 1 && g_name) {                                   /* the name as typed (also when the field was not left with Return) */
        const char *src = (const char *)((struct StringInfo *)g_name->SpecialInfo)->Buffer;
        int n = 0;
        while (*src == ' ') src++;
        for (; *src && n < NC_NAME_LEN - 1; src++) nc->name[n++] = (*src == ':' || *src == '/' || *src == '"') ? '_' : *src;   /* it becomes a file name */
        while (n > 0 && nc->name[n - 1] == ' ') n--;
        nc->name[n] = 0;
    }
out:
    if (w) CloseWindow(w);
    FreeGadgets(gl);
    if (dri) FreeScreenDrawInfo(s, dri);
    if (vi) FreeVisualInfo(vi);
    if (pv_buf) { FreeVec(pv_buf); pv_buf = NULL; }
    if (saved_map) { FreeVec(saved_map); saved_map = NULL; }
    return done;                                                 /* -1: the window could not be opened */
}

/* ---- the "Play scenario" window ----
 * The eight scenarios, four in a row: a small picture of each map (read from res/snro.NNN; the running city is not
 * touched), the year above it, a button with the city's name below it. A click on the button or on the picture, or the
 * keys 1..8, choose; Cancel, Esc or the close gadget go back. The pictures are twice as large when the screen has room. */
static const char *const scen_label[8] = { N_("Dullsville 1900"), N_("San Francisco 1906"), N_("Hamburg 1944"), N_("Bern 1965"),
                                           N_("Tokyo 1957"), N_("Detroit 1972"), N_("Boston 2010"), N_("Rio de Janeiro 2047") };
#define SC_MAPOFS (6 * 480 + 240)                                /* the map in a scenario file: after the histories */

struct sc_layout { int px, pw, ph, cw, ch, gap, fh, bh, iw, ih, y_bot; };

static void sc_layout(struct Screen *s, int namew, int px, struct sc_layout *L)
{
    L->px = px; L->gap = 12; L->fh = s->Font->ta_YSize; L->bh = L->fh + 6;
    L->pw = WORLD_X * px + 4; L->ph = WORLD_Y * px + 4;
    L->cw = L->pw > namew ? L->pw : namew;
    L->ch = L->fh + 4 + L->ph + 4 + L->bh;
    L->iw = 4 * L->cw + 5 * L->gap;
    L->y_bot = L->gap + 2 * L->ch + L->gap + 8;
    L->ih = L->y_bot + L->bh + 8;
}
static int sc_x(const struct sc_layout *L, int i) { return L->gap + (i % 4) * (L->cw + L->gap); }    /* the cell, inside the window */
static int sc_y(const struct sc_layout *L, int i) { return L->gap + (i / 4) * (L->ch + L->gap); }

static void sc_draw(struct Window *w, struct DrawInfo *dri, APTR vi, const struct sc_layout *L, char years[][8],
                    UBYTE *pv, short *m, const struct newcity_hooks *h)
{
    int bl = w->BorderLeft, bt = w->BorderTop;
    fill_bg(w, dri);
    for (int i = 0; i < 8; i++) {
        char fn[40];
        BPTR f;
        int ok = 0, x = bl + sc_x(L, i) + (L->cw - L->pw) / 2, y = bt + sc_y(L, i) + L->fh + 4;
        text_at(w, dri, bl + sc_x(L, i) + (L->cw - tlen(years[i])) / 2, bt + sc_y(L, i), years[i]);
        DrawBevelBox(w->RPort, x, y, L->pw, L->ph, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
        snprintf(fn, sizeof fn, "PROGDIR:res/snro.%d%d%d", i + 1, i + 1, i + 1);
        if ((f = Open((CONST_STRPTR)fn, MODE_OLDFILE))) {
            ok = Seek(f, SC_MAPOFS, OFFSET_BEGINNING) >= 0 && Read(f, m, WORLD_X * WORLD_Y * sizeof(short)) == WORLD_X * WORLD_Y * (long)sizeof(short);
            Close(f);
        }
        if (ok) {
            map_preview_of(m, pv, WORLD_X * L->px, L->px);
            h->blit(pv, WORLD_X * L->px, w->RPort, x + 2, y + 2, WORLD_X * L->px, WORLD_Y * L->px);
        }
    }
}

int scenario_dialog(struct Window *parent, const struct newcity_hooks *h)
{
    struct Screen *s = parent->WScreen;
    APTR vi = GetVisualInfoA(s, NULL);
    struct DrawInfo *dri = GetScreenDrawInfo(s);
    struct Gadget *gl = NULL, *g;
    struct NewGadget ng;
    struct Window *w = NULL;
    struct sc_layout L;
    UBYTE *pv = NULL;
    short *m = NULL;
    char names[8][40], years[8][8];
    int done = -1, namew = 0, cnw;
    lay_rp = &s->RastPort;
    if (!vi || !dri) goto out;
    for (int i = 0; i < 8; i++) {                                /* "San Francisco 1906": name and year */
        const char *l = T(scen_label[i]), *sp = strrchr(l, ' ');
        if (sp && sp[1] >= '0' && sp[1] <= '9') { snprintf(names[i], sizeof names[i], "%.*s", (int)(sp - l), l); snprintf(years[i], sizeof years[i], "%s", sp + 1); }
        else { snprintf(names[i], sizeof names[i], "%s", l); years[i][0] = 0; }
        if (tlen(names[i]) + 16 > namew) namew = tlen(names[i]) + 16;
    }
    sc_layout(s, namew, 2, &L);                                  /* large pictures when they fit, else small */
    if (L.iw + s->WBorLeft + s->WBorRight > s->Width || L.ih + s->WBorTop + L.fh + 1 + s->WBorBottom > s->Height - s->BarHeight - 1)
        sc_layout(s, namew, 1, &L);
    cnw = tlen(T("Cancel")) + 24;
    if (cnw < 80) cnw = 80;
    if (!(pv = AllocVec((long)WORLD_X * L.px * WORLD_Y * L.px, MEMF_ANY)) || !(m = AllocVec(WORLD_X * WORLD_Y * sizeof(short), MEMF_ANY))) goto out;

    {   int bl = s->WBorLeft, bt = s->WBorTop + L.fh + 1;
        g = CreateContext(&gl);
        memset(&ng, 0, sizeof ng);
        ng.ng_VisualInfo = vi; ng.ng_TextAttr = s->Font; ng.ng_Height = L.bh; ng.ng_Flags = PLACETEXT_IN;
        for (int i = 0; i < 8; i++) {
            ng.ng_LeftEdge = bl + sc_x(&L, i); ng.ng_TopEdge = bt + sc_y(&L, i) + L.fh + 4 + L.ph + 4; ng.ng_Width = L.cw;
            ng.ng_GadgetText = (UBYTE *)names[i]; ng.ng_GadgetID = 1 + i;
            g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        }
        ng.ng_LeftEdge = bl + L.iw - L.gap - cnw; ng.ng_TopEdge = bt + L.y_bot; ng.ng_Width = cnw;
        ng.ng_GadgetText = (UBYTE *)T("Cancel"); ng.ng_GadgetID = 100;
        g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        if (!g) goto out;
    }
    w = open_dialog(parent, T("Play scenario"), L.iw, L.ih, gl, -1, -1);
    if (!w) goto out;
    ModifyIDCMP(w, w->IDCMPFlags | IDCMP_MOUSEBUTTONS);
    busy(w, 1);
    sc_draw(w, dri, vi, &L, years, pv, m, h);
    busy(w, 0);
    if (h->test_shot) { h->test_shot("scenario"); done = 0; }      /* test: a picture, then cancel */

    while (done < 0) {
        struct IntuiMessage *msg;
        int redraw = 0;
        while (done < 0 && (msg = GT_GetIMsg(w->UserPort))) {
            ULONG cl = msg->Class; UWORD code = msg->Code; struct Gadget *mg = (struct Gadget *)msg->IAddress;
            int mx = msg->MouseX - w->BorderLeft, my = msg->MouseY - w->BorderTop;
            if (cl == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(w); GT_EndRefresh(w, TRUE); redraw = 1; }
            GT_ReplyIMsg(msg);
            if (cl == IDCMP_CLOSEWINDOW) done = 0;
            else if (cl == IDCMP_VANILLAKEY && code == 27) done = 0;
            else if (cl == IDCMP_VANILLAKEY && code >= '1' && code <= '8') done = code - '0';
            else if (cl == IDCMP_GADGETUP) done = mg->GadgetID == 100 ? 0 : mg->GadgetID;
            else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTDOWN)  /* a click on a picture */
                for (int i = 0; i < 8; i++) {
                    int x = sc_x(&L, i) + (L.cw - L.pw) / 2, y = sc_y(&L, i) + L.fh + 4;
                    if (mx >= x && mx < x + L.pw && my >= y && my < y + L.ph) done = 1 + i;
                }
        }
        if (redraw && done < 0) sc_draw(w, dri, vi, &L, years, pv, m, h);
        if (done >= 0) break;
        h->refresh();
        Wait((1UL << w->UserPort->mp_SigBit) | h->shared_sigs);
    }
out:
    if (w) CloseWindow(w);
    FreeGadgets(gl);
    if (dri) FreeScreenDrawInfo(s, dri);
    if (vi) FreeVisualInfo(vi);
    if (pv) FreeVec(pv);
    if (m) FreeVec(m);
    return done;                                                 /* 1..8, 0 = cancelled, -1 = no window */
}

/* ---- a list to pick one entry from (Display > Manage graphics sets > Delete graphics set...) ---- */
int list_dialog(struct Window *parent, const char *title, const char *text, const char *const *items, int n, int sel,
                const char *ok, const struct newcity_hooks *h)
{
    struct Screen *s = parent->WScreen;
    APTR vi = GetVisualInfoA(s, NULL);
    struct DrawInfo *dri = GetScreenDrawInfo(s);
    struct Gadget *gl = NULL, *g;
    struct NewGadget ng;
    struct Window *w = NULL;
    struct List list;
    struct Node *nodes = NULL;
    int done = -1, fh = s->Font->ta_YSize, rows = n + 1 < 8 ? (n + 1 < 4 ? 4 : n + 1) : 8, bw, lw, iw, ih, bh = fh + 6, last = -1;
    ULONG ls = 0, lm = 0;
    lay_rp = &s->RastPort;
    if (!vi || !dri || n <= 0 || !(nodes = AllocVec(n * sizeof *nodes, MEMF_CLEAR))) goto out;
    list.lh_Head = (struct Node *)&list.lh_Tail; list.lh_Tail = NULL; list.lh_TailPred = (struct Node *)&list.lh_Head;
    for (int i = 0; i < n; i++) { nodes[i].ln_Name = (char *)items[i]; AddTail(&list, &nodes[i]); }
    if (sel < 0 || sel >= n) sel = 0;
    lw = tlen(text) + 4;
    for (int i = 0; i < n; i++) if (tlen(items[i]) + 40 > lw) lw = tlen(items[i]) + 40;
    bw = tlen(ok) > tlen(T("Cancel")) ? tlen(ok) : tlen(T("Cancel"));
    bw += 24; if (bw < 80) bw = 80;
    if (lw < 2 * bw + 16) lw = 2 * bw + 16;
    iw = lw + 16;
    ih = 8 + fh + 6 + rows * fh + 4 + 8 + bh + 8;

    {   int bl = s->WBorLeft, bt = s->WBorTop + fh + 1;
        g = CreateContext(&gl);
        memset(&ng, 0, sizeof ng);
        ng.ng_VisualInfo = vi; ng.ng_TextAttr = s->Font;
        ng.ng_LeftEdge = bl + 8; ng.ng_TopEdge = bt + 8 + fh + 6; ng.ng_Width = lw; ng.ng_Height = rows * fh + 4; ng.ng_GadgetID = 1;
        g = CreateGadget(LISTVIEW_KIND, g, &ng, GTLV_Labels, (ULONG)&list, GTLV_ShowSelected, 0, GTLV_Selected, sel, GTLV_Top, sel >= rows ? sel - rows + 1 : 0, TAG_DONE);
        ng.ng_Flags = PLACETEXT_IN; ng.ng_Height = bh; ng.ng_Width = bw;
        ng.ng_TopEdge = bt + ih - 8 - bh;
        ng.ng_LeftEdge = bl + 8; ng.ng_GadgetText = (UBYTE *)ok; ng.ng_GadgetID = 2;
        g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        ng.ng_LeftEdge = bl + iw - 8 - bw; ng.ng_GadgetText = (UBYTE *)T("Cancel"); ng.ng_GadgetID = 3;
        g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        if (!g) goto out;
    }
    w = open_dialog(parent, title, iw, ih, gl, -1, -1);
    if (!w) goto out;
    fill_bg(w, dri);
    text_at(w, dri, w->BorderLeft + 8, w->BorderTop + 8, text);
    if (h->test_shot) h->test_shot("list");
    if (h->test_shot || h->answer_self) done = sel;                  /* test: the preselected entry */

    while (done == -1) {
        struct IntuiMessage *msg;
        while (done == -1 && (msg = GT_GetIMsg(w->UserPort))) {
            ULONG cl = msg->Class, sec = msg->Seconds, mic = msg->Micros; UWORD code = msg->Code; struct Gadget *mg = (struct Gadget *)msg->IAddress;
            if (cl == IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(w); GT_EndRefresh(w, TRUE);
                fill_bg(w, dri); text_at(w, dri, w->BorderLeft + 8, w->BorderTop + 8, text);
            }
            GT_ReplyIMsg(msg);
            if (cl == IDCMP_CLOSEWINDOW) done = -2;
            else if (cl == IDCMP_VANILLAKEY && code == 27) done = -2;
            else if (cl == IDCMP_VANILLAKEY && code == 13) done = sel;
            else if (cl == IDCMP_GADGETUP && mg->GadgetID == 1) {     /* a click on an entry; twice = take it */
                if ((int)code == last && DoubleClick(ls, lm, sec, mic)) done = code;
                sel = last = code; ls = sec; lm = mic;
            }
            else if (cl == IDCMP_GADGETUP) done = mg->GadgetID == 2 ? sel : -2;
        }
        if (done != -1) break;
        h->refresh();
        Wait((1UL << w->UserPort->mp_SigBit) | h->shared_sigs);
    }
out:
    if (w) CloseWindow(w);
    FreeGadgets(gl);
    if (dri) FreeScreenDrawInfo(s, dri);
    if (vi) FreeVisualInfo(vi);
    if (nodes) FreeVec(nodes);
    return done;                                                     /* the index, -2 = cancelled, -1 = no window */
}

/* ---- the settings window ----
 * Two columns of groups, each a ridge frame with its title on the top line: on the left Game, Messages and At program
 * start, on the right Display and Sound. Check boxes for the switches, cycle gadgets for difficulty, language, graphics
 * set and sound output, sliders for the two volumes. OK (Return) gives 1 with the values in st, Cancel (Esc) 0. */
enum { SG_OK = 1, SG_CANCEL, SG_LEVEL, SG_LANG, SG_SET, SG_OUT, SG_FX, SG_AMB, SG_CHECK = 20 };

static const char *const st_label[ST_N] = {
    N_("Auto Bulldoze"), N_("Auto Budget"), N_("Disasters"), N_("In the status line"), N_("As windows"), N_("Jump to events"),
    N_("Show start menu"), N_("Ask for screen mode"), N_("Tool icons of the set"), N_("Classic tool icons"),
    N_("City animation"), N_("World animation"), N_("Sound"), N_("Ambient sounds"), N_("Speak tool names") };

/* the groups: title, then the rows; a row is a check box (0..ST_N-1) or a gadget (-SG_...) */
#define SROWS 7
static const struct sgroup { const char *title; int col; signed char row[SROWS]; } sgroups[5] = {
    { N_("Game"),             0, { ST_BULLDOZE, ST_BUDGET, ST_DISASTERS, -SG_LEVEL, 99 } },
    { N_("Messages"),         0, { ST_MSGS, ST_NOTICES, ST_AUTOGO, 99 } },
    { N_("At program start"), 0, { ST_STARTMENU, ST_ASKMODE, -SG_LANG, 99 } },
    { N_("Display"),          1, { -SG_SET, ST_SETICONS, ST_CLASSIC, ST_ANIM, ST_WORLD, 99 } },
    { N_("Sound options"),    1, { ST_SOUND, ST_AMBIENT, ST_SPEAK, -SG_OUT, -SG_FX, -SG_AMB, 99 } },
};

static int cyc_width(const char *const *l)                      /* the widest label + the cycle symbol */
{
    int w = 0;
    for (; l && *l; l++) if (tlen(*l) > w) w = tlen(*l);
    return w + 36;
}

static int lab_x[6], lab_y[6], nlab;                           /* the labels above cycle gadgets and sliders (inside the window) */
static const char *lab_s[6];

static void st_frames(struct Window *w, struct DrawInfo *dri, APTR vi, const int *gx, const int *gy, const int *gw, const int *gh, int fh)
{
    struct RastPort *rp = w->RPort;
    for (int i = 0; i < nlab; i++) text_at(w, dri, w->BorderLeft + lab_x[i], w->BorderTop + lab_y[i], lab_s[i]);
    for (int k = 0; k < 5; k++) {
        const char *t = T(sgroups[k].title);
        int x = w->BorderLeft + gx[k], y = w->BorderTop + gy[k];
        DrawBevelBox(rp, x, y, gw[k], gh[k], GT_VisualInfo, (ULONG)vi, GTBB_FrameType, BBFT_RIDGE, GTBB_Recessed, TRUE, TAG_DONE);
        SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
        RectFill(rp, x + 8, y - fh / 2, x + 8 + tlen(t) + 7, y + fh / 2 + 1);   /* the title interrupts the top line */
        text_at(w, dri, x + 12, y - fh / 2, t);
    }
}

static const char *st_glabel(int id)                            /* the label above a cycle gadget or slider (the output has none) */
{
    return id == SG_LEVEL ? T("Difficulty:") : id == SG_LANG ? T("Language") : id == SG_SET ? T("Graphics set")
         : id == SG_FX ? T("Effects volume") : id == SG_AMB ? T("Ambient volume") : NULL;
}
static int st_rowh(int id, int fh, int pitch) { return id >= 0 || !st_glabel(-id) ? pitch : fh + 5 + pitch; }

int settings_dialog(struct Window *parent, struct settings *st, const struct newcity_hooks *h)
{
    struct Screen *s = parent->WScreen;
    APTR vi = GetVisualInfoA(s, NULL);
    struct DrawInfo *dri = GetScreenDrawInfo(s);
    struct Gadget *gl = NULL, *g, *chk[ST_N], *outg = NULL;
    struct NewGadget ng;
    struct Window *w = NULL;
    const char *lev[4];
    int done = -1, fh = s->Font->ta_YSize, bh = fh + 6, cbh = fh + 3 > 11 ? fh + 3 : 11, pitch = (bh > cbh ? bh : cbh) + 3;
    int bl = s->WBorLeft, bt = s->WBorTop + fh + 1;
    int gx[5], gy[5], gw[5], gh[5], colw[2] = { 0, 0 }, lw[2] = { 0, 0 }, cw[2] = { 0, 0 }, coly[2], iw, ih, okw;
    int slw = 100, levw;
    struct settings v = *st;
    lay_rp = &s->RastPort;
    levw = tlen("100%") + 4;                                    /* (after lay_rp: the screen's font) */
    nlab = 0;
    memset(chk, 0, sizeof chk);
    if (!vi || !dri) goto out;
    for (int i = 0; i < 3; i++) lev[i] = T(lab_level[i]);
    lev[3] = NULL;

    /* widths: a column is as wide as its widest check box (26 + text), label or cycle gadget; the labels of the cycle
     * gadgets and sliders stand above them (next to them the long ones would make the window wider than 640) */
    for (int k = 0; k < 5; k++) {
        int c = sgroups[k].col;
        for (int r = 0; r < SROWS && sgroups[k].row[r] != 99; r++) {
            int id = sgroups[k].row[r], need;
            if (id >= 0) need = 26 + 8 + tlen(T(st_label[id]));
            else {
                id = -id;
                need = id == SG_LEVEL ? cyc_width(lev) : id == SG_LANG ? cyc_width(st->lang_labels) : id == SG_SET ? cyc_width(st->set_labels)
                     : id == SG_OUT ? cyc_width(st->out_labels) : slw + 8 + levw;
                if (st_glabel(id) && tlen(st_glabel(id)) > need) need = tlen(st_glabel(id));
            }
            if (need > colw[c]) colw[c] = need;
        }
    }
    (void)lw; (void)cw;
    /* group frames: 8 px inside, the title line half a font above the first row */
    coly[0] = coly[1] = 8 + fh / 2;
    for (int k = 0; k < 5; k++) {
        int c = sgroups[k].col, hh = 0;
        for (int r = 0; r < SROWS && sgroups[k].row[r] != 99; r++) hh += st_rowh(sgroups[k].row[r], fh, pitch);
        gx[k] = c == 0 ? 8 : 8 + colw[0] + 16 + 8;
        gw[k] = colw[c] + 16;
        gy[k] = coly[c];
        gh[k] = fh / 2 + 6 + hh + 4;
        coly[c] += gh[k] + fh + 4;
    }
    iw = 8 + colw[0] + 16 + 8 + colw[1] + 16 + 8;
    ih = (coly[0] > coly[1] ? coly[0] : coly[1]) - fh + 4 + bh + 8;
    okw = tlen(T("Cancel")) + 24;
    if (okw < 100) okw = 100;

    g = CreateContext(&gl);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = vi; ng.ng_TextAttr = s->Font;
    for (int k = 0; k < 5; k++) {
        int c = sgroups[k].col, y = bt + gy[k] + fh / 2 + 6;
        for (int r = 0; r < SROWS && sgroups[k].row[r] != 99 && g; r++) {
            int id = sgroups[k].row[r], x = bl + gx[k] + 8, rh = st_rowh(id, fh, pitch);
            if (id >= 0) {
                ng.ng_LeftEdge = x; ng.ng_TopEdge = y + (pitch - 3 - cbh) / 2; ng.ng_Width = 26; ng.ng_Height = cbh;
                ng.ng_GadgetText = (UBYTE *)T(st_label[id]); ng.ng_Flags = PLACETEXT_RIGHT; ng.ng_GadgetID = SG_CHECK + id;
                g = chk[id] = CreateGadget(CHECKBOX_KIND, g, &ng, GTCB_Checked, st->on[id], GTCB_Scaled, TRUE, TAG_DONE);
                y += rh;
                continue;
            }
            id = -id;
            ng.ng_GadgetText = NULL; ng.ng_Flags = 0; ng.ng_GadgetID = id;
            if (st_glabel(id) && nlab < 6) { lab_x[nlab] = x - bl; lab_y[nlab] = y - bt + 3; lab_s[nlab++] = st_glabel(id); }   /* drawn by st_frames, left-aligned above */
            ng.ng_LeftEdge = x; ng.ng_TopEdge = y + rh - pitch + (pitch - 3 - bh) / 2; ng.ng_Height = bh;
            if (id == SG_FX || id == SG_AMB) {
                ng.ng_Width = colw[c] - 8 - levw; ng.ng_TopEdge = y + rh - pitch + (pitch - 3 - (fh + 2)) / 2; ng.ng_Height = fh + 2;
                g = CreateGadget(SLIDER_KIND, g, &ng, GTSL_Min, 0, GTSL_Max, 100, GTSL_Level, id == SG_FX ? st->fxvol : st->ambvol,
                                 GTSL_LevelFormat, (ULONG)"%3ld%%", GTSL_MaxLevelLen, 4, GTSL_LevelPlace, PLACETEXT_RIGHT,
                                 GA_RelVerify, TRUE, TAG_DONE);
            } else {
                ng.ng_Width = colw[c];
                g = CreateGadget(CYCLE_KIND, g, &ng, GTCY_Labels, (ULONG)(id == SG_LEVEL ? lev : id == SG_LANG ? st->lang_labels : id == SG_SET ? st->set_labels : st->out_labels),
                                 GTCY_Active, id == SG_LEVEL ? st->level : id == SG_LANG ? st->lang : id == SG_SET ? st->tileset : st->output, TAG_DONE);
                if (id == SG_OUT) outg = g;
            }
            y += rh;
        }
    }
    if (g) {
        ng.ng_Flags = PLACETEXT_IN; ng.ng_Height = bh; ng.ng_Width = okw; ng.ng_TopEdge = bt + ih - 8 - bh;
        ng.ng_LeftEdge = bl + 8; ng.ng_GadgetText = (UBYTE *)T("OK"); ng.ng_GadgetID = SG_OK;
        g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        ng.ng_LeftEdge = bl + iw - 8 - okw; ng.ng_GadgetText = (UBYTE *)T("Cancel"); ng.ng_GadgetID = SG_CANCEL;
        g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    }
    if (!g) goto out;

    w = open_dialog(parent, T("Settings"), iw, ih, gl, -1, -1);
    if (!w) goto out;
    fill_bg(w, dri);
    st_frames(w, dri, vi, gx, gy, gw, gh, fh);
    if (h->test_shot) { h->test_shot("settings"); done = 1; }      /* test: a picture, then OK with the values unchanged */
    int ticks_left = h->answer_self;
    if (h->live) ModifyIDCMP(w, w->IDCMPFlags | IDCMP_INTUITICKS);   /* the ambient sounds keep playing and follow the switches and sliders */

    while (done < 0) {
        struct IntuiMessage *m;
        while (done < 0 && (m = GT_GetIMsg(w->UserPort))) {
            ULONG cl = m->Class; UWORD code = m->Code; struct Gadget *mg = (struct Gadget *)m->IAddress;
            if (cl == IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(w); GT_EndRefresh(w, TRUE);
                fill_bg(w, dri); st_frames(w, dri, vi, gx, gy, gw, gh, fh);
            }
            GT_ReplyIMsg(m);
            if (cl == IDCMP_CLOSEWINDOW) done = 0;
            else if (cl == IDCMP_VANILLAKEY) { if (code == 27) done = 0; else if (code == 13) done = 1; }
            else if (cl == IDCMP_INTUITICKS) { if (h->live) h->live(&v); if (h->answer_self > 0 && --ticks_left <= 0) done = 0; }   /* test: Cancel after answer_self ticks */
            else if ((cl == IDCMP_GADGETUP || cl == IDCMP_MOUSEMOVE) && mg) {
                if (mg->GadgetID >= SG_CHECK && mg->GadgetID < SG_CHECK + ST_N) v.on[mg->GadgetID - SG_CHECK] = (mg->Flags & GFLG_SELECTED) ? 1 : 0;
                switch (mg->GadgetID) {
                case SG_OK: done = 1; break;
                case SG_CANCEL: done = 0; break;
                case SG_LEVEL: v.level = code; break;
                case SG_LANG: v.lang = code; break;
                case SG_SET: v.tileset = code; break;
                case SG_OUT: v.output = code; break;
                case SG_FX: v.fxvol = (WORD)code; break;
                case SG_AMB: v.ambvol = (WORD)code; break;
                }
                if (h->live) {
                    int want = v.output;
                    h->live(&v);
                    if (v.output != want && outg) GT_SetGadgetAttrs(outg, w, NULL, GTCY_Active, v.output, TAG_DONE);   /* that AHI unit did not open: show what plays */
                }
            }
        }
        if (done >= 0) break;
        h->refresh();
        Wait((1UL << w->UserPort->mp_SigBit) | h->shared_sigs);
    }
    if (done == 1) {
        for (int i = 0; i < ST_N; i++) if (chk[i]) v.on[i] = (chk[i]->Flags & GFLG_SELECTED) ? 1 : 0;
        *st = v;
    }
out:
    if (w) CloseWindow(w);
    FreeGadgets(gl);
    if (dri) FreeScreenDrawInfo(s, dri);
    if (vi) FreeVisualInfo(vi);
    return done;
}

/* ---- the budget window ---- */
enum { BG_OK = 1, BG_CANCEL, BG_AUTO, BG_MINUS = 10, BG_PLUS = 20 };     /* BG_MINUS + row, BG_PLUS + row */

static const char *const bd_top[4] = { N_("Taxes collected"), N_("Funds paid"), N_("Cash flow"), N_("Current funds") };
static const char *const bd_row[4] = { N_("Tax rate"), N_("Road fund"), N_("Fire fund"), N_("Police fund") };

struct bd_lay { int fh, bh, pitch, L, numw, bw, vw, cw, gx, gw, gy1, gh1, gy2, gh2, rows1, rows2, colx; };

static void bd_field(struct Window *w, APTR vi, int x, int y, int fw, int fh, int bh, const char *s, int pen_bg, int pen_fg)
{
    struct RastPort *rp = w->RPort;
    x += w->BorderLeft; y += w->BorderTop;
    DrawBevelBox(rp, x, y, fw, bh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, pen_bg);
    RectFill(rp, x + 2, y + 1, x + fw - 3, y + bh - 2);
    SetAPen(rp, pen_fg); SetDrMd(rp, JAM1);
    Move(rp, x + fw - 6 - tlen(s), y + (bh - fh) / 2 + rp->TxBaseline);
    Text(rp, (STRPTR)s, strlen(s));
}

static void bd_right(struct Window *w, struct DrawInfo *dri, int xr, int cw, int y, const char *s)   /* black text, right edge xr, column cw wide */
{
    struct RastPort *rp = w->RPort;
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, w->BorderLeft + xr - cw, w->BorderTop + y, w->BorderLeft + xr - 1, w->BorderTop + y + rp->TxHeight - 1);   /* the old number */
    text_at(w, dri, w->BorderLeft + xr - tlen(s), w->BorderTop + y, s);
}

static void bd_values(struct Window *w, struct DrawInfo *dri, APTR vi, const struct bd_lay *l, const struct budget_view *v)
{
    const char *top[4] = { v->collected, v->paid, v->flow, v->current };
    char b[16];
    for (int i = 0; i < 4; i++) {
        int y = l->rows1 + i * l->pitch;
        int fg = i == 2 && v->flow_sign < 0 ? v->pen_red : i == 2 && v->flow_sign > 0 ? v->pen_green : v->pen_text;
        bd_field(w, vi, l->gx + l->gw - 10 - l->numw, y, l->numw, l->fh, l->bh, top[i], v->pen_field, fg);
    }
    for (int r = 0; r < 4; r++) {
        int y = l->rows2 + r * l->pitch;
        sprintf(b, "%d%%", r ? v->pct[r - 1] : v->tax);
        bd_field(w, vi, l->colx + l->bw + 2, y, l->vw, l->fh, l->bh, b, v->pen_field, v->pen_text);
        if (r) {
            int ty = y + (l->bh - l->fh) / 2, cx = l->colx + 2 * l->bw + l->vw + 4 + 12;
            bd_right(w, dri, cx + l->cw, l->cw, ty, v->want[r - 1]);
            bd_right(w, dri, cx + l->cw + 8 + l->cw, l->cw, ty, v->got[r - 1]);
        }
    }
}

static void bd_frames(struct Window *w, struct DrawInfo *dri, APTR vi, const struct bd_lay *l, const struct budget_view *v)
{
    struct RastPort *rp = w->RPort;
    char t1[48];
    const char *title[2] = { t1, T("Tax and funds") };
    int gy[2] = { l->gy1, l->gy2 }, gh[2] = { l->gh1, l->gh2 };
    if (v->year) sprintf(t1, T("Annual statement %d"), v->year); else strcpy(t1, T("Annual statement"));
    for (int k = 0; k < 2; k++) {
        int x = w->BorderLeft + l->gx, y = w->BorderTop + gy[k];
        DrawBevelBox(rp, x, y, l->gw, gh[k], GT_VisualInfo, (ULONG)vi, GTBB_FrameType, BBFT_RIDGE, GTBB_Recessed, TRUE, TAG_DONE);
        SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
        RectFill(rp, x + 8, y - l->fh / 2, x + 8 + tlen(title[k]) + 7, y + l->fh / 2 + 1);
        text_at(w, dri, x + 12, y - l->fh / 2, title[k]);
    }
    for (int i = 0; i < 4; i++) {
        text_at(w, dri, w->BorderLeft + l->gx + 10, w->BorderTop + l->rows1 + i * l->pitch + (l->bh - l->fh) / 2, T(bd_top[i]));
        text_at(w, dri, w->BorderLeft + l->gx + 10, w->BorderTop + l->rows2 + i * l->pitch + (l->bh - l->fh) / 2, T(bd_row[i]));
    }
    {   int cx = l->colx + 2 * l->bw + l->vw + 4 + 12, hy = l->rows2 - l->fh - 4;     /* column headings */
        text_at(w, dri, w->BorderLeft + cx + l->cw - tlen(T("needed")), w->BorderTop + hy, T("needed"));
        text_at(w, dri, w->BorderLeft + cx + 2 * l->cw + 8 - tlen(T("paid")), w->BorderTop + hy, T("paid"));
    }
    bd_values(w, dri, vi, l, v);
}

int budget_dialog(struct Window *parent, struct budget_view *b, const struct newcity_hooks *h)
{
    struct Screen *s = parent->WScreen;
    APTR vi = GetVisualInfoA(s, NULL);
    struct DrawInfo *dri = GetScreenDrawInfo(s);
    struct Gadget *gl = NULL, *g, *autog = NULL;
    struct NewGadget ng;
    struct Window *w = NULL;
    struct bd_lay l;
    struct budget_view v = *b;
    int done = -1, iw, ih, okw, cbh, need;
    lay_rp = &s->RastPort;
    if (!vi || !dri) goto out;
    memset(&l, 0, sizeof l);
    l.fh = s->Font->ta_YSize; l.bh = l.fh + 6; l.pitch = l.bh + 4;
    cbh = l.fh + 3 > 11 ? l.fh + 3 : 11;
    for (int i = 0; i < 4; i++) { if (tlen(T(bd_top[i])) > l.L) l.L = tlen(T(bd_top[i])); if (tlen(T(bd_row[i])) > l.L) l.L = tlen(T(bd_row[i])); }
    l.numw = tlen("-$999,999,999") + 12;
    l.bw = tlen("+") + 14; if (l.bw < 20) l.bw = 20;
    l.vw = tlen("100%") + 12;
    l.cw = tlen("$9,999,999");
    if (tlen(T("needed")) > l.cw) l.cw = tlen(T("needed"));
    if (tlen(T("paid")) > l.cw) l.cw = tlen(T("paid"));
    l.gx = 8;
    l.colx = l.gx + 10 + l.L + 12;
    l.gw = l.colx - l.gx + 2 * l.bw + l.vw + 4 + 12 + 2 * l.cw + 8 + 10;
    need = 10 + l.L + 12 + l.numw + 10; if (need > l.gw) l.gw = need;
    need = 10 + 26 + 8 + tlen(T("Auto Budget (every year without this window)")) + 10; if (need > l.gw) l.gw = need;
    l.gy1 = 8 + l.fh / 2;
    l.rows1 = l.gy1 + l.fh / 2 + 6;
    l.gh1 = l.fh / 2 + 6 + 4 * l.pitch + 2;
    l.gy2 = l.gy1 + l.gh1 + l.fh + 4;
    l.rows2 = l.gy2 + l.fh / 2 + 6 + l.fh + 4;
    l.gh2 = l.fh / 2 + 6 + l.fh + 4 + 5 * l.pitch + 2;
    okw = tlen(T("Cancel")) + 24; if (tlen(T("Continue")) + 24 > okw) okw = tlen(T("Continue")) + 24; if (okw < 100) okw = 100;
    iw = l.gx + l.gw + 8;
    ih = l.gy2 + l.gh2 + 8 + l.bh + 8;

    g = CreateContext(&gl);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = vi; ng.ng_TextAttr = s->Font;
    {   int bl = s->WBorLeft, bt = s->WBorTop + l.fh + 1;
        for (int r = 0; r < 4 && g; r++) {
            ng.ng_TopEdge = bt + l.rows2 + r * l.pitch; ng.ng_Height = l.bh; ng.ng_Width = l.bw; ng.ng_Flags = PLACETEXT_IN;
            ng.ng_LeftEdge = bl + l.colx; ng.ng_GadgetText = (UBYTE *)"-"; ng.ng_GadgetID = BG_MINUS + r;
            g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
            ng.ng_LeftEdge = bl + l.colx + l.bw + 2 + l.vw + 2; ng.ng_GadgetText = (UBYTE *)"+"; ng.ng_GadgetID = BG_PLUS + r;
            g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        }
        if (g) {
            ng.ng_LeftEdge = bl + l.gx + 10; ng.ng_TopEdge = bt + l.rows2 + 4 * l.pitch + (l.bh - cbh) / 2; ng.ng_Width = 26; ng.ng_Height = cbh;
            ng.ng_GadgetText = (UBYTE *)T("Auto Budget (every year without this window)"); ng.ng_Flags = PLACETEXT_RIGHT; ng.ng_GadgetID = BG_AUTO;
            g = autog = CreateGadget(CHECKBOX_KIND, g, &ng, GTCB_Checked, v.autob, GTCB_Scaled, TRUE, TAG_DONE);
        }
        if (g) {
            ng.ng_Flags = PLACETEXT_IN; ng.ng_Height = l.bh; ng.ng_Width = okw; ng.ng_TopEdge = bt + ih - 8 - l.bh;
            ng.ng_LeftEdge = bl + 8; ng.ng_GadgetText = (UBYTE *)T("Continue"); ng.ng_GadgetID = BG_OK;
            g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
            ng.ng_LeftEdge = bl + iw - 8 - okw; ng.ng_GadgetText = (UBYTE *)T("Cancel"); ng.ng_GadgetID = BG_CANCEL;
            g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
        }
    }
    if (!g) goto out;

    w = open_dialog(parent, T("Budget"), iw, ih, gl, -1, -1);
    if (!w) goto out;
    fill_bg(w, dri);
    bd_frames(w, dri, vi, &l, &v);
    if (h->test_shot) { h->test_shot("budget"); done = 1; }       /* test: a picture, then Continue */
    if (h->tick) ModifyIDCMP(w, w->IDCMPFlags | IDCMP_INTUITICKS);

    while (done < 0) {
        struct IntuiMessage *m;
        while (done < 0 && (m = GT_GetIMsg(w->UserPort))) {
            ULONG cl = m->Class; UWORD code = m->Code; struct Gadget *mg = (struct Gadget *)m->IAddress;
            if (cl == IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(w); GT_EndRefresh(w, TRUE);
                fill_bg(w, dri); bd_frames(w, dri, vi, &l, &v);
            }
            GT_ReplyIMsg(m);
            if (cl == IDCMP_CLOSEWINDOW) done = 1;                     /* the close gadget means Continue, as before */
            else if (cl == IDCMP_VANILLAKEY) { if (code == 27) done = 0; else if (code == 13) done = 1; }
            else if (cl == IDCMP_INTUITICKS) { if (h->tick) h->tick(); }
            else if (cl == IDCMP_GADGETUP && mg) {
                int id = mg->GadgetID;
                if (id == BG_OK) done = 1;
                else if (id == BG_CANCEL) done = 0;
                else if (id >= BG_MINUS && id < BG_MINUS + 4 && h->step) { h->step(&v, id - BG_MINUS, -1); bd_values(w, dri, vi, &l, &v); }
                else if (id >= BG_PLUS && id < BG_PLUS + 4 && h->step) { h->step(&v, id - BG_PLUS, 1); bd_values(w, dri, vi, &l, &v); }
            }
        }
        if (done >= 0) break;
        h->refresh();
        Wait((1UL << w->UserPort->mp_SigBit) | h->shared_sigs);
    }
    v.autob = autog && (autog->Flags & GFLG_SELECTED) ? 1 : 0;
    *b = v;
out:
    if (w) CloseWindow(w);
    FreeGadgets(gl);
    if (dri) FreeScreenDrawInfo(s, dri);
    if (vi) FreeVisualInfo(vi);
    return done;
}
