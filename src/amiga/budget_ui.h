#ifndef BUDGET_UI_H
#define BUDGET_UI_H
#include <exec/types.h>
struct budget_view;
extern int budget_pending;                    /* the core asked for the budget: main opens the window (budget_dialog) */
void budget_show(void);                       /* core asked for the budget ("UIShowBudgetAndWait") */
void budget_set_totals(const char *cmd);      /* "UISetBudget ..." (not needed: budget_show takes the figures) */
void budget_set_values(const char *cmd);      /* "UISetBudgetValues ..." */
void budget_fill(struct budget_view *v);      /* the figures and settings for the window */
void budget_step(void *v, int row, int delta);   /* - or + in row 0 tax, 1 road, 2 fire, 3 police; refills v */
void budget_close(int keep, int autob);       /* Continue (keep) or Cancel; Auto Budget as set in the window; resumes */
#endif
