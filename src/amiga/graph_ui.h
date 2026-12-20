#ifndef GRAPH_UI_H
#define GRAPH_UI_H
#include <exec/types.h>
struct Screen;
struct Window;
struct Gadget;
extern int graph_visible;
void graph_pens(int field, int grid, const int series[6]);   /* screen pens of the dark field, its grid lines and the six curves */
void graph_size(struct Screen *s, int *w, int *h);   /* inner size of the window for the screen's font (also makes the layout) */
struct Gadget *graph_gadgets(struct Screen *s);      /* range, series and Close gadgets for WA_Gadgets (after graph_size) */
void graph_free_gadgets(void);                       /* after the window is closed */
void graph_render(struct Window *w);                 /* draws the whole inside of the window */
void graph_plot(struct Window *w);                   /* only the curves, the year axis and the title (new data, other range) */
int  graph_gadget(struct Window *w, struct Gadget *g, int code);   /* a gadget message; returns 1 when the window should close */
int  graph_click(int x, int y);                      /* inside coordinates: a click on a series name toggles it; returns 0 */
void graph_close(void);
void graph_set_range(int years);
#endif
