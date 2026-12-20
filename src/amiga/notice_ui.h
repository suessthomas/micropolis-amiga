#ifndef NOTICE_UI_H
#define NOTICE_UI_H
#include <exec/types.h>
struct Screen;
struct Window;
struct Gadget;
extern int notice_visible;
int  notice_load(void);                      /* res/notices.txt */
void notice_free(void);                      /* at exit */
void notice_show(int id);                    /* "UIShowPicture id" and the win/lose notices; ignores unknown ids */
void notice_show_text(const char *title, const char *text);   /* free text, lines separated by newline characters */
void notice_pens(int field, int text);       /* screen pens of the dark text field and its text */
void notice_size(struct Screen *s, int *w, int *h);   /* inner size for the screen's font and the current text (makes the layout) */
void notice_render(struct Window *w);        /* draws the whole inside of the window */
struct Gadget *notice_gadgets(struct Screen *s);   /* the GadTools Continue button for WA_Gadgets (after notice_size) */
void notice_free_gadgets(void);              /* after the window is closed */
int  notice_click(int x, int y);
void notice_close(void);
#endif
