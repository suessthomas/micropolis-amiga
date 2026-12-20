/* Event notices ("pictures" in the core: pollution/crime/traffic alerts, disasters, city growth, win/lose).
 * The core sends "UIShowPicture <id>"; title and text are the original ones, extracted from upstream
 * res/micropolis.tcl into res/notices.txt by tools/convert_assets.py (titles in normal case there).
 * The window is drawn with the screen's font like the evaluation window: the title, the text in a dark sunken field,
 * a GadTools "Continue" button; its height follows the text. A panel window of main.c (shared message port, main
 * passes its messages through GT_FilterIMsg). */
/* sim.h declares a GetSprite() that clashes with graphics.library's */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "l10n.h"
#include "gfx.h"
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include "notice_ui.h"
#include "panel_look.h"

#define MAX_NOTICES 64
#define MAX_LINES 40                          /* the window grows with the text, up to the screen height */
#define LINE_CHARS 160                        /* bytes per wrapped line (the wrap itself goes by pixels) */

struct notice { int id; char *title; char *body; };
static struct notice notices[MAX_NOTICES];
static int nnotices;

int notice_visible;
static const struct notice *cur;
static char lines[MAX_LINES][LINE_CHARS + 2];
static int nlines;

/* the layout, made by notice_size for the screen's font */
static struct RastPort *lay;
static int fh, lh, tw, maxl, iw, ih, fx, fy, fw, fhgt, btn_x, btn_y, btn_w, btn_h, pen_field, pen_text;
static int tlen(const char *s) { return lay ? TextLength(lay, (STRPTR)s, strlen(s)) : 8 * (int)strlen(s); }

static char *notice_buf;                     /* res/notices.txt; the notices point into it */

int notice_load(void)
{
    BPTR f = Open((CONST_STRPTR)"PROGDIR:res/notices.txt", MODE_OLDFILE);
    char *buf, *p;
    LONG len;
    if (!f) return 0;
    Seek(f, 0, OFFSET_END);
    len = Seek(f, 0, OFFSET_BEGINNING);
    buf = AllocVec(len + 1, MEMF_ANY);
    if (!buf || Read(f, buf, len) != len) { Close(f); if (buf) FreeVec(buf); return 0; }
    Close(f);
    buf[len] = 0;
    notice_buf = buf;
    for (p = buf; *p && nnotices < MAX_NOTICES; ) {
        char *eol = strchr(p, '\n'), *t, *b;
        if (!eol) eol = p + strlen(p);
        *eol = 0;
        t = strchr(p, '|');
        b = t ? strchr(t + 1, '|') : NULL;
        if (t && b) {
            *t = 0; *b = 0;
            notices[nnotices].id = atoi(p);
            notices[nnotices].title = t + 1;
            notices[nnotices].body = b + 1;
            nnotices++;
        }
        p = eol + 1;
    }
    return 1;
}

void notice_free(void)
{
    if (notice_buf) { FreeVec(notice_buf); notice_buf = NULL; }
    nnotices = 0;
    cur = NULL;
}

/* word-wrap the body (with "\n" escape sequences for line breaks) into lines[], at most tw pixels wide */
static void wrap(const char *s)
{
    char word[LINE_CHARS], test[LINE_CHARS * 2 + 2];
    int wl = 0, full = 0;
    nlines = 0;
    lines[0][0] = 0;
#define NEWLINE() do { if (nlines < maxl - 1) { nlines++; lines[nlines][0] = 0; } else full = 1; } while (0)   /* no more room: the rest is left out */
    for (;; s++) {
        int end = (*s == 0), brk = (s[0] == '\\' && s[1] == 'n') || *s == '\n';
        if (*s == ' ' || end || brk) {
            if (wl && !full) {
                word[wl] = 0;
                if (lines[nlines][0]) {
                    sprintf(test, "%s %s", lines[nlines], word);
                    if (tlen(test) > tw || strlen(test) > LINE_CHARS) NEWLINE();
                }
                if (!full) {
                    if (lines[nlines][0]) strcat(lines[nlines], " ");
                    strcat(lines[nlines], word);
                }
            }
            wl = 0;
            if (end) break;
            if (brk && !full) { NEWLINE(); if (*s == '\\') s++; }
            else if (brk && *s == '\\') s++;
        } else if (wl < LINE_CHARS / 2) {
            word[wl++] = *s;
        }
    }
    nlines++;
    while (nlines > 1 && !lines[nlines - 1][0]) nlines--;       /* no empty lines at the end */
}

void notice_show(int id)
{
    for (int i = 0; i < nnotices; i++) {
        if (notices[i].id == id) {
            cur = &notices[i];
            notice_visible = 1;
            return;
        }
    }
}

void notice_show_text(const char *title, const char *text)       /* free text instead of a table entry (About box) */
{
    static struct notice custom;
    static char tbuf[80], bbuf[900];
    strncpy(tbuf, title, sizeof tbuf - 1); tbuf[sizeof tbuf - 1] = 0;
    strncpy(bbuf, text, sizeof bbuf - 1); bbuf[sizeof bbuf - 1] = 0;
    custom.id = -1; custom.title = tbuf; custom.body = bbuf;
    cur = &custom;
    notice_visible = 1;
}

void notice_close(void) { notice_visible = 0; cur = NULL; }

static const char *title_of(void) { return cur ? (cur->id < 0 ? cur->title : T(cur->title)) : ""; }
static const char *body_of(void) { return cur ? (cur->id < 0 ? cur->body : T(cur->body)) : ""; }

void notice_pens(int field, int text) { pen_field = field; pen_text = text; }

void notice_size(struct Screen *s, int *w, int *h)
{
    int bar = s->BarHeight + 1, tbar = s->WBorTop + s->Font->ta_YSize + 1;
    lay = &s->RastPort;
    fh = s->Font->ta_YSize; lh = fh + 4;                    /* line pitch: the screen font plus room between the lines */
    tw = 52 * tlen("n");                                    /* about 52 characters per line, as before */
    if (tw < 300) tw = 300;
    if (tw > s->Width - 80) tw = s->Width - 80;
    if (tlen(title_of()) > tw) tw = tlen(title_of()) < s->Width - 80 ? tlen(title_of()) : s->Width - 80;
    btn_w = tlen(T("Continue")) + 32; if (btn_w < 100) btn_w = 100;
    btn_h = fh + 6;
    /* lines that fit: screen height minus the title bar, window borders, title, frame, button and gaps */
    maxl = (s->Height - bar - 8 - tbar - s->WBorBottom - (8 + fh + 6) - 12 - (10 + btn_h + 8)) / lh;
    if (maxl > MAX_LINES) maxl = MAX_LINES;
    if (maxl < 3) maxl = 3;
    wrap(body_of());
    fx = 8; fy = 8 + fh + 6; fw = tw + 20; fhgt = nlines * lh + 12;
    iw = 8 + fw + 8;
    btn_x = (iw - btn_w) / 2; btn_y = fy + fhgt + 10;
    ih = btn_y + btn_h + 8;
    *w = iw; *h = ih;
}

static APTR gvi;
static struct Gadget *glist;

void notice_free_gadgets(void)
{
    if (glist) { FreeGadgets(glist); glist = NULL; }
    if (gvi) { FreeVisualInfo(gvi); gvi = NULL; }
}

struct Gadget *notice_gadgets(struct Screen *s)
{
    struct NewGadget ng;
    struct Gadget *g;
    notice_free_gadgets();
    if (!(gvi = GetVisualInfoA(s, NULL))) return NULL;
    g = CreateContext(&glist);
    memset(&ng, 0, sizeof ng);
    ng.ng_VisualInfo = gvi; ng.ng_TextAttr = s->Font;
    ng.ng_LeftEdge = s->WBorLeft + btn_x; ng.ng_TopEdge = s->WBorTop + s->Font->ta_YSize + 1 + btn_y;
    ng.ng_Width = btn_w; ng.ng_Height = btn_h;
    ng.ng_GadgetText = (UBYTE *)T("Continue"); ng.ng_Flags = PLACETEXT_IN; ng.ng_GadgetID = 1;
    g = CreateGadget(BUTTON_KIND, g, &ng, TAG_DONE);
    if (!g) { notice_free_gadgets(); return NULL; }
    return glist;
}

void notice_render(struct Window *w)
{
    struct RastPort *rp = w->RPort;
    struct DrawInfo *dri = GetScreenDrawInfo(w->WScreen);
    APTR vi = GetVisualInfoA(w->WScreen, NULL);
    int bl = w->BorderLeft, bt = w->BorderTop;
    if (!dri || !vi || !cur) goto out;
    lay = &w->WScreen->RastPort;
    SetAPen(rp, dri->dri_Pens[BACKGROUNDPEN]);
    RectFill(rp, bl, bt, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
    SetDrMd(rp, JAM1);
    SetAPen(rp, dri->dri_Pens[TEXTPEN]);
    Move(rp, bl + fx + 4, bt + 8 + rp->TxBaseline);
    Text(rp, (STRPTR)title_of(), strlen(title_of()));
    DrawBevelBox(rp, bl + fx, bt + fy, fw, fhgt, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_DONE);
    SetAPen(rp, pen_field);
    RectFill(rp, bl + fx + 2, bt + fy + 1, bl + fx + fw - 3, bt + fy + fhgt - 2);
    SetAPen(rp, pen_text);
    for (int i = 0; i < nlines; i++) {
        Move(rp, bl + fx + 10, bt + fy + 6 + i * lh + rp->TxBaseline);
        Text(rp, (STRPTR)lines[i], strlen(lines[i]));
    }
    RefreshGList(w->FirstGadget, w, NULL, -1);                 /* the Continue button again (the background covered it) */
out:
    if (vi) FreeVisualInfo(vi);
    if (dri) FreeScreenDrawInfo(w->WScreen, dri);
}

int notice_click(int x, int y) { (void)x; (void)y; return notice_visible; }   /* Continue is a gadget */
