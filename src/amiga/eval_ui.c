/* City evaluation window: public opinion, worst problems, statistics and score (mirrors upstream res/wscore.tcl; the
 * numbers arrive as "UISetEvaluation" notifications from w_eval.c). Drawn with the screen's font and GadTools bevel
 * boxes in the style of the budget and settings windows, with a GadTools Close button; it does not stop the game: a
 * panel window of main.c on the shared message port (main passes its messages through GT_FilterIMsg) that calls
 * eval_render instead of the frame buffer copy. */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include "l10n.h"
#include "eval_ui.h"

int eval_visible;

static char f[18][40];       /* changed score p0 p1 p2 p3 v0 v1 v2 v3 pop delta assessed class level yes no title */
static int pen_field, pen_text, pen_red, pen_green, pen_yellow, pen_blue;
static const char *const stat_label[5] = { N_("Population"), N_("Net migration"), N_("Assessed value"), N_("Category"), N_("Game level") };

/* the layout, made by eval_size for the screen's font */
static struct RastPort *lay;
static int pw, fh, fbh, pitch, colL, colR, gyL1, ghL1, gyL2, ghL2, gyR1, ghR1, gyR2, ghR2, iw, ih, Lp, Ls, vw, qsplit;
static int btn_x, btn_y, btn_w, btn_h;
static char qline[2][80];
#define PAD 8                                   /* text inside a group frame: from its left and right edge */

static int tlen(const char *s) { return TextLength(lay, (STRPTR)s, strlen(s)); }

void eval_set(const char *cmd)
{
    const char *s = cmd;
    for (int i = 0; i < 18; i++) {
        const char *b = strchr(s, '{'), *e = b ? strchr(b, '}') : NULL;
        size_t n;
        if (!b || !e) { f[i][0] = 0; continue; }
        n = (size_t)(e - b - 1);
        if (n > 39) n = 39;
        memcpy(f[i], b + 1, n); f[i][n] = 0;
        s = e + 1;
    }
}

void eval_pens(int field, int text, int red, int green, int yellow, int blue)
{
    pen_field = field; pen_text = text; pen_red = red; pen_green = green; pen_yellow = yellow; pen_blue = blue;
}

static void split_question(int maxw)                 /* the question on one line, or on two at the space nearest the middle */
{
    const char *q = T("Is the mayor doing a good job?");
    int n = (int)strlen(q), best = -1;
    strncpy(qline[0], q, 79); qline[0][79] = 0; qline[1][0] = 0;
    if (tlen(q) <= maxw) return;
    for (int i = 0; i < n; i++) if (q[i] == ' ' && (best < 0 || abs(i - n / 2) < abs(best - n / 2))) best = i;
    if (best < 0 || best > 78) return;
    memcpy(qline[0], q, (size_t)best); qline[0][best] = 0;
    strncpy(qline[1], q + best + 1, 79); qline[1][79] = 0;
}

void eval_size(struct Screen *s, int *w, int *h)
{
    int need, hl, hr;
    lay = &s->RastPort;
    fh = s->Font->ta_YSize; fbh = fh + 6; pitch = fbh + 4;
    Lp = 0;
    {   static const char *const pr[] = { "CRIME", "POLLUTION", "HOUSING COSTS", "TAXES", "TRAFFIC", "UNEMPLOYMENT", "FIRES", NULL };
        for (int i = 0; pr[i]; i++) if (tlen(T(pr[i])) > Lp) Lp = tlen(T(pr[i]));   /* the width does not change when the problems do (core's w_eval.c names) */
    }
    if (tlen(T("Yes")) > Lp) Lp = tlen(T("Yes"));
    if (tlen(T("No")) > Lp) Lp = tlen(T("No"));
    Ls = 0;
    for (int i = 0; i < 5; i++) if (tlen(T(stat_label[i])) > Ls) Ls = tlen(T(stat_label[i]));
    if (tlen(T("Annual change")) > Ls) Ls = tlen(T("Annual change"));
    vw = tlen("$99,999,999") + 12;                            /* assessed values of big cities stay below 100 million */
    for (int i = 10; i <= 14; i++) if (tlen(T(f[i])) + 12 > vw) vw = tlen(T(f[i])) + 12;
    {   static const char *const cl[] = { "VILLAGE", "TOWN", "CITY", "CAPITAL", "METROPOLIS", "MEGALOPOLIS", NULL };
        for (int i = 0; cl[i]; i++) if (tlen(T(cl[i])) + 12 > vw) vw = tlen(T(cl[i])) + 12;
    }
    colL = PAD + Lp + 8 + 64 + 8 + tlen("100%") + PAD;
    split_question(colL - 20);
    need = PAD + tlen(qline[0]) + PAD; if (need > colL) colL = need;
    need = PAD + tlen(qline[1]) + PAD; if (need > colL) colL = need;
    need = tlen(T("The worst problems")) + 40; if (need > colL) colL = need;
    pw = tlen("100%"); if (tlen(T("Poll")) > pw) pw = tlen(T("Poll"));   /* the problems: name, poll share, strength bar */
    need = PAD + Lp + 8 + pw + 12 + (tlen(T("Strength")) > 64 ? tlen(T("Strength")) : 64) + PAD; if (need > colL) colL = need;
    colR = PAD + Ls + 12 + vw + PAD;
    need = tlen(T("Statistics")) + 40; if (need > colR) colR = need;
    need = tlen(T("Overall score")) + 40; if (need > colR) colR = need;
    qsplit = qline[1][0] ? 2 : 1;
    gyL1 = 8 + fh / 2;
    ghL1 = fh / 2 + 6 + qsplit * (fh + 3) + 4 + 2 * pitch + 2;
    gyL2 = gyL1 + ghL1 + fh + 4;
    ghL2 = fh / 2 + 6 + fh + 4 + 4 * pitch + 2;                /* a heading line, four problems */
    gyR1 = gyL1;
    ghR1 = fh / 2 + 6 + 5 * pitch + 2;
    gyR2 = gyR1 + ghR1 + fh + 4;
    ghR2 = fh / 2 + 6 + 2 * pitch + 12 + 2;
    hl = gyL2 + ghL2; hr = gyR2 + ghR2;
    if (hl < hr) ghL2 += hr - hl; else ghR2 += hl - hr;          /* both columns end on the same line */
    btn_w = tlen(T("Close")) + 32; if (btn_w < 100) btn_w = 100;
    btn_h = fbh;
    iw = 8 + colL + 8 + colR + 8;
    ih = (hl > hr ? hl : hr) + 8 + btn_h + 8;
    btn_x = (iw - btn_w) / 2; btn_y = ih - 8 - btn_h;
    *w = iw; *h = ih;
}

/* ---- drawing (x, y inside the window) ---- */
static struct Window *ww;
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

static void field(int x, int y, int w, const char *s, int fg)         /* a dark sunken field, the text right-aligned */
{
    struct RastPort *rp = ww->RPort;
    DrawBevelBox(rp, BL + x, BT + y, w, fbh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, pen_field);
    RectFill(rp, BL + x + 2, BT + y + 1, BL + x + w - 3, BT + y + fbh - 2);
    text(x + w - 6 - tlen(s), y + (fbh - fh) / 2, s, fg);
}

static void bar(int x, int y, int w, int h, int permille, int pen)    /* a dark sunken trough, filled to permille */
{
    struct RastPort *rp = ww->RPort;
    int fw;
    DrawBevelBox(rp, BL + x, BT + y, w, h, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, pen_field);
    RectFill(rp, BL + x + 2, BT + y + 1, BL + x + w - 3, BT + y + h - 2);
    if (permille < 0) permille = 0;
    if (permille > 1000) permille = 1000;
    fw = (w - 4) * permille / 1000;
    if (fw > 0) { SetAPen(rp, pen); RectFill(rp, BL + x + 2, BT + y + 2, BL + x + 2 + fw - 1, BT + y + h - 3); }
}

static void group(int x, int y, int w, int h, const char *title)
{
    struct RastPort *rp = ww->RPort;
    DrawBevelBox(rp, BL + x, BT + y, w, h, GT_VisualInfo, (ULONG)vi, GTBB_FrameType, BBFT_RIDGE, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, BL + x + 8, BT + y - fh / 2, BL + x + 8 + tlen(title) + 7, BT + y + fh / 2 + 1);
    text(x + 12, y - fh / 2, title, dri->dri_Pens[TEXTPEN]);
}

static int pct(const char *s) { return atoi(s); }               /* "62%" -> 62 */

static const char *nice(const char *key, char *b)             /* "CRIME" -> "Crime", translated (Latin-1); b has 40 bytes */
{
    const unsigned char *t = (const unsigned char *)T(key);
    int n = 0;
    for (; *t && n < 39; t++, n++) {
        unsigned char c = *t;
        if (n > 0 && b[n - 1] != ' ' && ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7))) c += 0x20;
        b[n] = (char)c;
    }
    b[n] = 0;
    return b;
}
static const char *prob(int i) { static char b[4][40]; return nice(f[2 + i], b[i]); }

static const char *signed_num(const char *v, char *b)         /* "12" -> "+12" (the core sends no plus sign) */
{
    if (v[0] && v[0] != '-' && atoi(v) != 0) { sprintf(b, "+%.30s", v); return b; }
    return v;
}

void eval_render(struct Window *w)
{
    static char title[80];
    int ink, xL = 8, xR = 8 + colL + 8, y;
    struct RastPort *rp = w->RPort;
    ww = w;
    vi = GetVisualInfoA(w->WScreen, NULL);
    dri = GetScreenDrawInfo(w->WScreen);
    if (!vi || !dri) goto out;
    lay = &w->WScreen->RastPort;
    ink = dri->dri_Pens[TEXTPEN];
    if (!strncmp(f[17], "City Evaluation", 15)) snprintf(title, sizeof title, "%s%s", T("City Evaluation"), f[17] + 15);   /* translate the words, keep the year */
    else snprintf(title, sizeof title, "%s", f[17][0] ? T(f[17]) : T("City Evaluation"));
    SetWindowTitles(w, (UBYTE *)title, (UBYTE *)-1);
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, BL, BT, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);

    /* left: the poll and the worst problems */
    group(xL, gyL1, colL, ghL1, T("Public opinion"));
    y = gyL1 + fh / 2 + 6;
    text(xL + PAD, y, qline[0], ink); y += fh + 3;
    if (qline[1][0]) { text(xL + PAD, y, qline[1], ink); y += fh + 3; }
    y += 4;
    for (int k = 0; k < 2; k++) {
        const char *v = f[15 + k];
        int bw = colL - PAD - Lp - 8 - 8 - tlen("100%") - PAD;
        text(xL + PAD, y + (fbh - fh) / 2, T(k ? "No" : "Yes"), ink);
        bar(xL + PAD + Lp + 8, y + 2, bw, fbh - 4, pct(v) * 10, k ? pen_red : pen_green);
        text(xL + colL - PAD - tlen(v), y + (fbh - fh) / 2, v, ink);
        y += pitch;
    }
    group(xL, gyL2, colL, ghL2, T("The worst problems"));
    {   int px = xL + PAD + Lp + 8 + pw, bx = px + 12, bw = xL + colL - PAD - bx;   /* right edge of the poll share; the strength bar */
        y = gyL2 + fh / 2 + 6;
        text(px - tlen(T("Poll")), y, T("Poll"), ink);
        text(bx, y, T("Strength"), ink);
        y += fh + 4;
        for (int i = 0; i < 4; i++) {
            int k = ProblemOrder[i], v, lim, pen;
            if (!f[2 + i][0] || f[2 + i][0] == ' ' || k < 0 || k > 6) { y += pitch; continue; }   /* fewer than four problems */
            v = ProblemTable[k];
            /* the colour: red above the limit at which the game itself complains (s_msg.c), green below; blue where the game
             * has no such limit (housing costs, unemployment, fires) */
            lim = k == 0 ? 100 : k == 1 ? 60 : k == 3 ? 120 : k == 4 ? 60 : -1;
            pen = lim < 0 ? pen_blue : v > lim ? pen_red : pen_green;
            text(xL + PAD, y + (fbh - fh) / 2, prob(i), ink);
            text(px - tlen(f[6 + i]), y + (fbh - fh) / 2, f[6 + i], ink);
            bar(bx, y + 2, bw, fbh - 4, v * 1000 / 255, pen);   /* the game's own value, 0..255 */
            y += pitch;
        }
    }

    /* right: statistics and score */
    group(xR, gyR1, colR, ghR1, T("Statistics"));
    y = gyR1 + fh / 2 + 6;
    for (int i = 0; i < 5; i++) {
        text(xR + PAD, y + (fbh - fh) / 2, T(stat_label[i]), ink);
        char sb[40];
        field(xR + colR - PAD - vw, y, vw, i >= 3 ? nice(f[10 + i], sb) : i == 1 ? signed_num(f[11], sb) : f[10 + i], pen_text);
        y += pitch;
    }
    group(xR, gyR2, colR, ghR2, T("Overall score"));
    y = gyR2 + fh / 2 + 6;
    text(xR + PAD, y + (fbh - fh) / 2, T("Score"), ink);
    field(xR + colR - PAD - vw, y, vw, f[1], pen_text);
    y += pitch;
    text(xR + PAD, y + (fbh - fh) / 2, T("Annual change"), ink);
    {   char sb[40];
        field(xR + colR - PAD - vw, y, vw, signed_num(f[0], sb), f[0][0] == '-' ? pen_red : atoi(f[0]) > 0 ? pen_green : pen_text);
    }
    y += pitch;
    bar(xR + PAD, y, colR - 2 * PAD, 10, atoi(f[1]), pen_green);      /* the score on its scale 0..1000 */

    RefreshGList(w->FirstGadget, w, NULL, -1);                 /* the Close button again (the background covered it) */
out:
    if (dri) FreeScreenDrawInfo(w->WScreen, dri);
    if (vi) FreeVisualInfo(vi);
    dri = NULL; vi = NULL;
}

void eval_close(void) { eval_visible = 0; }

int eval_click(int x, int y) { (void)x; (void)y; return 1; }   /* the Close button is a gadget (GADGETUP in main.c) */

/* the GadTools Close button, for a window with the screen's standard borders (after eval_size) */
static APTR gvi;
static struct Gadget *glist;

struct Gadget *eval_gadgets(struct Screen *s)
{
    struct NewGadget ng;
    struct Gadget *g;
    eval_free_gadgets();
    if (!(gvi = GetVisualInfoA(s, NULL))) return NULL;
    g = CreateContext(&glist);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = gvi; ng.ng_TextAttr = s->Font;
    ng.ng_LeftEdge = s->WBorLeft + btn_x; ng.ng_TopEdge = s->WBorTop + s->Font->ta_YSize + 1 + btn_y;
    ng.ng_Width = btn_w; ng.ng_Height = btn_h;
    ng.ng_GadgetText = (UBYTE *)T("Close"); ng.ng_Flags = PLACETEXT_IN; ng.ng_GadgetID = 1;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    if (!g) { eval_free_gadgets(); return NULL; }
    return glist;
}

void eval_free_gadgets(void)                                    /* after the window is closed */
{
    if (glist) { FreeGadgets(glist); glist = NULL; }
    if (gvi) { FreeVisualInfo(gvi); gvi = NULL; }
}
