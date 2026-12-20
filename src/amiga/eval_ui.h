#ifndef EVAL_UI_H
#define EVAL_UI_H
#include <exec/types.h>
struct Screen;
struct Window;
extern int eval_visible;
void eval_set(const char *cmd);              /* "UISetEvaluation {..} x18": the core sends it whenever the numbers change */
void eval_pens(int field, int text, int red, int green, int yellow, int blue);   /* screen pens of the dark fields and the bars */
void eval_size(struct Screen *s, int *w, int *h);   /* inner size of the window for the screen's font (also makes the layout) */
void eval_render(struct Window *w);          /* draws the whole inside of the window */
int  eval_click(int x, int y);               /* inside coordinates (nothing to do: Close is a gadget) */
struct Gadget *eval_gadgets(struct Screen *s);   /* the GadTools Close button for WA_Gadgets (after eval_size); NULL = none */
void eval_free_gadgets(void);                 /* after the window is closed */
void eval_close(void);
#endif
