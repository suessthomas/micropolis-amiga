#ifndef QUERY_UI_H
#define QUERY_UI_H
struct Screen;
struct Window;
void query_pens(int field, int text, int green, int yellow, int red);   /* screen pens of the dark fields and the coloured values */
void query_size(struct Screen *s, int *w, int *h);   /* inner size of the window for the screen's font (also makes the layout) */
void query_render(struct Window *w, char f[6][24]);   /* draws the whole inside: f = zone, density, value, crime, pollution, growth (English, from the core) */
#endif
