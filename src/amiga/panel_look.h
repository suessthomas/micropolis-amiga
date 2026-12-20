/* The look of the self-drawn windows (evaluation, graphs, messages, query, overview map): grey like the Workbench, with
 * raised grey buttons and black text; what shows information (text, graphs) sits in dark sunken fields with white text,
 * as in the tool palette and the status bar. Only pens that a 16 colour ECS screen keeps: black, grey, white, dark blue. */
#ifndef PANEL_LOOK_H
#define PANEL_LOOK_H
#include <string.h>
#include "ui.h"
#include "gfx.h"

#define PL_BG    PEN_GREY                  /* window background */
#define PL_INK   0                         /* text on grey: black */
#define PL_FIELD PEN_BAR                   /* sunken fields: dark blue, text white (PEN_TEXT) */

static inline void pl_rect(UBYTE *fb, int stride, int x, int y, int w, int h, UBYTE c)
{
    for (int j = 0; j < h; j++) memset(fb + (y + j) * stride + x, c, (size_t)w);
}

/* a 1 pixel frame on the edge of x, y, w, h: up = raised (light top left), else sunken; corners grey as the Workbench's */
static inline void pl_bevel(UBYTE *fb, int stride, int x, int y, int w, int h, int up)
{
    UBYTE a = up ? PEN_TEXT : PL_INK, b = up ? PL_INK : PEN_TEXT;
    memset(fb + y * stride + x, a, (size_t)w);
    memset(fb + (y + h - 1) * stride + x, b, (size_t)w);
    for (int j = 0; j < h; j++) { fb[(y + j) * stride + x] = a; fb[(y + j) * stride + x + w - 1] = b; }
    fb[y * stride + x + w - 1] = PL_BG; fb[(y + h - 1) * stride + x] = PL_BG;
}

static inline void pl_field(UBYTE *fb, int stride, int x, int y, int w, int h)       /* dark, sunken */
{
    pl_rect(fb, stride, x, y, w, h, PL_FIELD);
    pl_bevel(fb, stride, x, y, w, h, 0);
    gfx_colors(PEN_TEXT, PL_FIELD);
}

static inline void pl_button(UBYTE *fb, int stride, int x, int y, int w, int h, const char *label, int pressed)
{
    pl_rect(fb, stride, x, y, w, h, PL_BG);
    pl_bevel(fb, stride, x, y, w, h, !pressed);
    gfx_colors(PL_INK, PL_BG);
    gfx_print_c(x + w / 2 + pressed, y + (h + 8) / 2 + pressed, label);
}

/* the window: grey, a heading in black at baseline y + 20 and a groove under it from y + 26 */
static inline void pl_window(UBYTE *fb, int stride, int x, int y, int w, int h, const char *heading)
{
    pl_rect(fb, stride, x, y, w, h, PL_BG);
    if (!heading) return;
    gfx_colors(PL_INK, PL_BG);
    gfx_print(x + 12, y + 20, heading);
    memset(fb + (y + 26) * stride + x + 8, PL_INK, (size_t)(w - 16));
    memset(fb + (y + 27) * stride + x + 8, PEN_TEXT, (size_t)(w - 16));
}
#endif
