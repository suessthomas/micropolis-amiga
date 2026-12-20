/* Query window ("UIShowZoneStatus"): zone, density, land value, crime, pollution and growth of the queried tile.
 * Drawn with the screen's font like the evaluation window: the labels, each value in a dark sunken field. Crime,
 * pollution and growth are coloured by their level (the core has four words for each, res/stri.202): the two good
 * ones green, the third yellow, the worst red; growth: declining red, stable plain, growing green. A panel window of
 * main.c that calls query_render instead of the frame buffer copy. */
#include <stdio.h>
#include <string.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include "l10n.h"
#include "query_ui.h"

static const char *const label[6] = { N_("Zone"), N_("Density"), N_("Value"), N_("Crime"), N_("Pollution"), N_("Growth") };
/* every word the core can send (res/stri.219 zones, res/stri.202 levels): the window keeps one width for all */
static const char *const words[] = {
    "Clear", "Water", "Trees", "Rubble", "Flood", "Radioactive Waste", "Fire", "Road", "Power", "Rail", "Residential",
    "Commercial", "Industrial", "Seaport", "Airport", "Coal Power", "Fire Department", "Police Department", "Stadium",
    "Nuclear Power", "Draw Bridge", "Radar Dish", "Fountain", "Steelers 38  Bears 3", "Ur 238",
    "Low", "Medium", "High", "Very High", "Slum", "Lower Class", "Middle Class", "Safe", "Light", "Moderate", "Dangerous",
    "None", "Heavy", "Very Heavy", "Declining", "Stable", "Slow Growth", "Fast Growth", NULL };
static const char *const level[3][4] = {                     /* rows 3..5, best first */
    { "Safe", "Light", "Moderate", "Dangerous" },
    { "None", "Moderate", "Heavy", "Very Heavy" },
    { "Fast Growth", "Slow Growth", "Stable", "Declining" },
};

static struct RastPort *lay;
static int fh, fbh, pitch, lw, vw, gw, gh, gy, iw, ih;
static int pen_field, pen_text, pen_green, pen_yellow, pen_red;
#define PAD 8

static int tlen(const char *s) { return TextLength(lay, (STRPTR)s, strlen(s)); }

void query_pens(int field, int text, int green, int yellow, int red)
{
    pen_field = field; pen_text = text; pen_green = green; pen_yellow = yellow; pen_red = red;
}

void query_size(struct Screen *s, int *w, int *h)
{
    lay = &s->RastPort;
    fh = s->Font->ta_YSize; fbh = fh + 6; pitch = fbh + 4;
    lw = 0;
    for (int i = 0; i < 6; i++) if (tlen(T(label[i])) > lw) lw = tlen(T(label[i]));
    vw = 0;
    for (int i = 0; words[i]; i++) if (tlen(T(words[i])) > vw) vw = tlen(T(words[i]));
    vw += 12;
    gw = PAD + lw + 12 + vw + PAD;
    if (tlen(T("Query zone status")) + 40 > gw) gw = tlen(T("Query zone status")) + 40;
    gy = 8 + fh / 2;
    gh = fh / 2 + 6 + 6 * pitch + 2;
    iw = 8 + gw + 8;
    ih = gy + gh + 8;
    *w = iw; *h = ih;
}

static int value_pen(int row, const char *v)
{
    if (row < 3) return pen_text;
    for (int k = 0; k < 4; k++) {
        if (strcmp(v, level[row - 3][k])) continue;
        if (row == 5) return k < 2 ? pen_green : k == 2 ? pen_text : pen_red;
        return k < 2 ? pen_green : k == 2 ? pen_yellow : pen_red;
    }
    return pen_text;
}

void query_render(struct Window *w, char f[6][24])
{
    struct RastPort *rp = w->RPort;
    struct DrawInfo *dri = GetScreenDrawInfo(w->WScreen);
    APTR vi = GetVisualInfoA(w->WScreen, NULL);
    int bl = w->BorderLeft, bt = w->BorderTop, gx = 8, y;
    const char *title = T("Query zone status");
    if (!dri || !vi) goto out;
    lay = &w->WScreen->RastPort;
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, bl, bt, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
    SetDrMd(rp, JAM1);
    /* the group frame with its title */
    DrawBevelBox(rp, bl + gx, bt + gy, gw, gh, GT_VisualInfo, (ULONG)vi, GTBB_FrameType, BBFT_RIDGE, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, bl + gx + 8, bt + gy - fh / 2, bl + gx + 8 + tlen(title) + 7, bt + gy + fh / 2 + 1);
    SetAPen(rp, dri->dri_Pens[TEXTPEN]);
    Move(rp, bl + gx + 12, bt + gy - fh / 2 + rp->TxBaseline);
    Text(rp, (STRPTR)title, strlen(title));
    y = gy + fh / 2 + 6;
    for (int i = 0; i < 6; i++) {
        const char *v = T(f[i]);
        int fx = gx + PAD + lw + 12;
        SetAPen(rp, dri->dri_Pens[TEXTPEN]);
        Move(rp, bl + gx + PAD, bt + y + (fbh - fh) / 2 + rp->TxBaseline);
        Text(rp, (STRPTR)T(label[i]), strlen(T(label[i])));
        DrawBevelBox(rp, bl + fx, bt + y, vw, fbh, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
        SetAPen(rp, pen_field);
        RectFill(rp, bl + fx + 2, bt + y + 1, bl + fx + vw - 3, bt + y + fbh - 2);
        SetAPen(rp, value_pen(i, f[i]));
        Move(rp, bl + fx + 6, bt + y + (fbh - fh) / 2 + rp->TxBaseline);
        Text(rp, (STRPTR)v, strlen(v));
        y += pitch;
    }
out:
    if (vi) FreeVisualInfo(vi);
    if (dri) FreeScreenDrawInfo(w->WScreen, dri);
}
