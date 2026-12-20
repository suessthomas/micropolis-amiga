/* History graphs: residential, commercial, industrial, money, crime and pollution over the last 10 years (monthly) or
 * 120 years (yearly), as in upstream's graph window. The data is the core's History10/History120 (120 values 0..255
 * each, oldest first), kept up to date by graphDoer(). A GadTools window in the style of the evaluation: the curves in
 * a dark sunken field with a year axis, the range as two radio buttons, the series as check boxes with their colour,
 * a Close button. It does not stop the game: a panel window of main.c on the shared message port (main passes its
 * messages through GT_FilterIMsg and hands the gadget messages to graph_gadget). */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
#include <stdio.h>
#include <string.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include "l10n.h"
#include "graph_ui.h"

int graph_visible;

static int range = 10;                     /* 10 or 120 years */
static int mask = 0x3f;                    /* shown series */
static const char *const names[6] = { N_("Residential"), N_("Commercial"), N_("Industrial"), N_("Money"), N_("Crime"), N_("Pollution") };
static int pen_field, pen_grid, pen_series[6];

enum { GID_RANGE = 1, GID_CLOSE, GID_SERIES };   /* GID_SERIES + s for series s */

/* the layout, made by graph_size for the screen's font */
static struct RastPort *lay;
static int fh, fbh, iw, ih, fx, fy, fw, fhh, px, py, pw, ph, ay;
static int gy, gh, rx, rw, cx, cw, colw[2], rowp, cbw, cbh, mxh;
static int btn_x, btn_y, btn_w, btn_h;
static const char *mx_labels[3];
#define PAD 8
#define SW 10                                   /* colour swatch of a series */

static int tlen(const char *s) { return TextLength(lay, (STRPTR)s, strlen(s)); }

void graph_pens(int field, int grid, const int series[6])
{
    pen_field = field; pen_grid = grid;
    for (int s = 0; s < 6; s++) pen_series[s] = series[s];
}

void graph_size(struct Screen *s, int *w, int *h)
{
    int need;
    lay = &s->RastPort;
    fh = s->Font->ta_YSize; fbh = fh + 6;
    mx_labels[0] = T("10 years"); mx_labels[1] = T("120 years"); mx_labels[2] = NULL;
    /* the groups below the curves: range (radio buttons) and series (check box, colour, name; two columns) */
    mxh = fh + 1 < 9 ? 9 : fh + 1;
    rw = PAD + 17 + 8 + (tlen(mx_labels[0]) > tlen(mx_labels[1]) ? tlen(mx_labels[0]) : tlen(mx_labels[1])) + PAD;
    need = tlen(T("Range")) + 40; if (need > rw) rw = need;
    cbw = 26; cbh = fh + 3 < 11 ? 11 : fh + 3;           /* GadTools' check box: 26 x 11 unless scaled (V39) */
    rowp = cbh + 4;
    for (int c = 0; c < 2; c++) {
        colw[c] = 0;
        for (int r = 0; r < 3; r++) { int l = tlen(T(names[r * 2 + c])); if (l > colw[c]) colw[c] = l; }
        colw[c] += cbw + 6 + SW + 6 + (c == 0 ? 16 : 0);
    }
    cw = PAD + colw[0] + colw[1] + PAD;
    need = tlen(T("Curves")) + 40; if (need > cw) cw = need;
    /* the curves: at least 360 x 160, as wide as the groups below */
    pw = 360; ph = 160;
    if (rw + 8 + cw - 4 > pw) pw = rw + 8 + cw - 4;
    fw = pw + 4; fhh = ph + 4;
    fx = 8; fy = 8; px = fx + 2; py = fy + 2;
    ay = fy + fhh + 4;                                   /* the year labels */
    iw = 8 + fw + 8;
    rx = 8; cx = iw - 8 - cw;
    gy = ay + fh + 6 + fh / 2;
    gh = fh / 2 + 6 + 3 * rowp + 2;
    need = fh / 2 + 6 + 2 * (mxh + 6) + 2; if (need > gh) gh = need;
    btn_w = tlen(T("Close")) + 32; if (btn_w < 100) btn_w = 100;
    btn_h = fbh;
    ih = gy + gh + 8 + btn_h + 8;
    btn_x = (iw - btn_w) / 2; btn_y = ih - 8 - btn_h;
    *w = iw; *h = ih;
}

/* ---- drawing (x, y inside the window) ---- */
static struct Window *ww, *last_win;
static struct DrawInfo *dri;
static APTR vi;
#define BL (ww->BorderLeft)
#define BT (ww->BorderTop)

static void text(int x, int y, const char *s, int pen)    /* y = top of the text */
{
    struct RastPort *rp = ww->RPort;
    SetAPen(rp, pen); SetDrMd(rp, JAM1);
    Move(rp, BL + x, BT + y + rp->TxBaseline);
    Text(rp, (STRPTR)s, strlen(s));
}

static void group(int x, int y, int w, int h, const char *title)
{
    struct RastPort *rp = ww->RPort;
    DrawBevelBox(rp, BL + x, BT + y, w, h, GT_VisualInfo, (ULONG)vi, GTBB_FrameType, BBFT_RIDGE, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, BL + x + 8, BT + y - fh / 2, BL + x + 8 + tlen(title) + 7, BT + y + fh / 2 + 1);
    text(x + 12, y - fh / 2, title, dri->dri_Pens[TEXTPEN]);
}

static int begin(struct Window *w)
{
    ww = last_win = w;
    vi = GetVisualInfoA(w->WScreen, NULL);
    dri = GetScreenDrawInfo(w->WScreen);
    lay = &w->WScreen->RastPort;
    return vi && dri;
}

static void end(struct Window *w)
{
    if (dri) FreeScreenDrawInfo(w->WScreen, dri);
    if (vi) FreeVisualInfo(vi);
    dri = NULL; vi = NULL;
}

/* the curves, the grid, the year axis and the window title */
static void plot(void)
{
    static char title[80];
    struct RastPort *rp = ww->RPort;
    long nowm = (long)StartingYear * 12 + (long)CityTime / 4;    /* the right edge: now, in months */
    long span = (long)range * 12, step = range == 10 ? 2 : 20;
    snprintf(title, sizeof title, T("History graphs - last %d years"), range);
    SetWindowTitles(ww, (UBYTE *)title, (UBYTE *)-1);
    SetAPen(rp, pen_field);
    RectFill(rp, BL + px, BT + py, BL + px + pw - 1, BT + py + ph - 1);
    SetAPen(rp, pen_grid);
    for (int g = 1; g < 4; g++) { Move(rp, BL + px, BT + py + g * ph / 4); Draw(rp, BL + px + pw - 1, BT + py + g * ph / 4); }
    for (int s = 0; s < 6; s++) {
        const unsigned char *h;
        if (!(mask & (1 << s)) || !(h = (range == 10 ? History10[s] : History120[s]))) continue;
        SetAPen(rp, pen_series[s]);
        Move(rp, BL + px, BT + py + ph - 1 - h[0] * (ph - 1) / 255);
        for (int i = 1; i < 120; i++) Draw(rp, BL + px + i * (pw - 1) / 119, BT + py + ph - 1 - h[i] * (ph - 1) / 255);
    }
    /* the year axis: a tick and a year every 2 (20) years */
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, BL + 0, BT + fy + fhh, BL + iw - 1, BT + ay + fh);
    {   long y0 = (nowm - span + 11) / 12, ink = dri->dri_Pens[TEXTPEN];
        int lastr = -1000;
        y0 = (y0 + step - 1) / step * step;
        for (long yr = y0; yr * 12 <= nowm; yr += step) {
            char b[12];
            int x = px + (int)((yr * 12 - (nowm - span)) * (pw - 1) / span), l;
            sprintf(b, "%ld", yr);
            l = tlen(b);
            SetAPen(rp, ink);
            Move(rp, BL + x, BT + fy + fhh); Draw(rp, BL + x, BT + fy + fhh + 2);
            x -= l / 2;
            if (x < 0) x = 0;
            if (x + l > iw) x = iw - l;
            if (x < lastr + 6) continue;                 /* no overlapping labels */
            text(x, ay, b, ink);
            lastr = x + l;
        }
    }
}

void graph_plot(struct Window *w)
{
    if (begin(w)) plot();
    end(w);
}

void graph_render(struct Window *w)
{
    struct RastPort *rp = w->RPort;
    int ink;
    if (!begin(w)) { end(w); return; }
    ink = dri->dri_Pens[TEXTPEN];
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, BL, BT, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
    DrawBevelBox(rp, BL + fx, BT + fy, fw, fhh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    plot();
    group(rx, gy, rw, gh, T("Range"));
    group(cx, gy, cw, gh, T("Curves"));
    for (int s = 0; s < 6; s++) {                        /* colour and name next to each check box */
        int x = cx + PAD + (s % 2 ? colw[0] : 0) + cbw + 6, y = gy + fh / 2 + 6 + (s / 2) * rowp;
        SetAPen(rp, dri->dri_Pens[SHADOWPEN]);
        RectFill(rp, BL + x, BT + y + (cbh - SW) / 2, BL + x + SW - 1, BT + y + (cbh - SW) / 2 + SW - 1);
        SetAPen(rp, pen_series[s]);
        RectFill(rp, BL + x + 1, BT + y + (cbh - SW) / 2 + 1, BL + x + SW - 2, BT + y + (cbh - SW) / 2 + SW - 2);
        text(x + SW + 6, y + (cbh - fh) / 2, T(names[s]), ink);
    }
    RefreshGList(w->FirstGadget, w, NULL, -1);           /* the gadgets again (the background covered them) */
    end(w);
}

void graph_close(void) { graph_visible = 0; }
void graph_set_range(int years) { range = years == 120 ? 120 : 10; }   /* debug: graph120 */

/* the gadgets */
static APTR gvi;
static struct Gadget *glist, *gser[6], *grange;

int graph_gadget(struct Window *w, struct Gadget *g, int code)
{
    int id = g ? g->GadgetID : 0;
    if (id == GID_CLOSE) return 1;
    if (id == GID_RANGE) range = code ? 120 : 10;
    else if (id >= GID_SERIES && id < GID_SERIES + 6) mask ^= 1 << (id - GID_SERIES);
    else return 0;
    graph_plot(w);
    return 0;
}

int graph_click(int x, int y)                            /* a click on a series' colour or name: as on its check box */
{
    for (int s = 0; s < 6; s++) {
        int sx = cx + PAD + (s % 2 ? colw[0] : 0) + cbw, sy = gy + fh / 2 + 6 + (s / 2) * rowp;
        if (x >= sx && x < sx + 6 + SW + 6 + tlen(T(names[s])) && y >= sy && y < sy + cbh && last_win && gser[s]) {
            mask ^= 1 << s;
            GT_SetGadgetAttrs(gser[s], last_win, NULL, GTCB_Checked, (mask >> s) & 1, TAG_DONE);
            graph_plot(last_win);
        }
    }
    return 0;
}

struct Gadget *graph_gadgets(struct Screen *s)
{
    struct NewGadget ng;
    struct Gadget *g;
    int ox = s->WBorLeft, oy = s->WBorTop + s->Font->ta_YSize + 1;
    graph_free_gadgets();
    if (!(gvi = GetVisualInfoA(s, NULL))) return NULL;
    g = CreateContext(&glist);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = gvi; ng.ng_TextAttr = s->Font;
    ng.ng_LeftEdge = ox + rx + PAD; ng.ng_TopEdge = oy + gy + fh / 2 + 6;
    ng.ng_Width = 17; ng.ng_Height = mxh;
    ng.ng_Flags = PLACETEXT_RIGHT; ng.ng_GadgetID = GID_RANGE;
    g = grange = CreateGadget(MX_KIND, g, &ng, GTMX_Labels, (ULONG)mx_labels, GTMX_Active, range == 120,
                              GTMX_Spacing, 6, GTMX_Scaled, TRUE, TAG_DONE);
    for (int k = 0; k < 6; k++) {
        ng.ng_LeftEdge = ox + cx + PAD + (k % 2 ? colw[0] : 0);
        ng.ng_TopEdge = oy + gy + fh / 2 + 6 + (k / 2) * rowp;
        ng.ng_Width = cbw; ng.ng_Height = cbh;
        ng.ng_GadgetText = NULL; ng.ng_Flags = 0; ng.ng_GadgetID = GID_SERIES + k;
        g = gser[k] = CreateGadget(CHECKBOX_KIND, g, &ng, GTCB_Checked, (mask >> k) & 1, GTCB_Scaled, TRUE, TAG_DONE);
    }
    ng.ng_LeftEdge = ox + btn_x; ng.ng_TopEdge = oy + btn_y;
    ng.ng_Width = btn_w; ng.ng_Height = btn_h;
    ng.ng_GadgetText = (UBYTE *)T("Close"); ng.ng_Flags = PLACETEXT_IN; ng.ng_GadgetID = GID_CLOSE;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    if (!g) { graph_free_gadgets(); return NULL; }
    return glist;
}

void graph_free_gadgets(void)
{
    if (glist) { FreeGadgets(glist); glist = NULL; }
    if (gvi) { FreeVisualInfo(gvi); gvi = NULL; }
    for (int k = 0; k < 6; k++) gser[k] = NULL;
    grange = NULL; last_win = NULL;
}
