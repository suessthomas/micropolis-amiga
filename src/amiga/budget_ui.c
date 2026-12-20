/* Budget: the core pauses itself and sends "UIShowBudgetAndWait"; budget_show remembers the figures of that moment and
 * main opens the GadTools window (budget_dialog in newcity_ui.c) from its loop. The settings (tax rate, road/fire/police
 * funding) are the core's own globals; - and + change them at once, Cancel puts the old ones back, Continue resumes.
 * Mirrors upstream res/wbudget.tcl + the Budget* procs in res/micropolis.tcl. */
#define GetSprite sim_GetSprite
#include "sim.h"
#include "ui.h"
#undef GetSprite
#include <stdio.h>
#include <string.h>
#include "l10n.h"
#include "gfx.h"
#include "budget_ui.h"
#include "newcity_ui.h"

extern float roadPercent, policePercent, firePercent;
extern QUAD roadMaxValue, policeMaxValue, fireMaxValue;
void UpdateFundEffects(void);
void UpdateBudget(void);
void UpdateBudgetWindow(void);
void Resume(void);
void drawBudgetWindow(void);
int makeDollarDecimalStr(char *numStr, char *dollarStr);
extern QUAD roadValue, policeValue, fireValue;

int budget_pending;                               /* the core asked for the budget: main opens the window */

static short old_tax;
static int old_road, old_fire, old_police;
static long snap_tax, snap_paid, snap_funds;        /* the figures when the core asked (it spends right after that) */

void budget_set_totals(const char *cmd) { (void)cmd; }   /* the figures are taken from the core's globals in budget_show */
void budget_set_values(const char *cmd) { (void)cmd; }

static int pct_of(float f) { return (int)(f * 100.0 + 0.5); }

void budget_show(void)
{
    if (!budget_pending) {                          /* remember the values for "Cancel" (as upstream's BudgetReset) */
        old_tax = CityTax;
        old_road = pct_of(roadPercent); old_fire = pct_of(firePercent); old_police = pct_of(policePercent);
        snap_tax = TaxFund; snap_paid = (long)roadValue + (long)fireValue + (long)policeValue; snap_funds = TotalFunds;
    }
    budget_pending = 1;
}

static void dollars(long n, char *out, int sign)    /* $1,234 (makeDollarDecimalStr), with + or - when sign; out has 24 bytes */
{
    char num[24], d[64];
    sprintf(num, "%ld", n < 0 ? -n : n);
    makeDollarDecimalStr(num, d);
    out[0] = sign && n < 0 ? '-' : sign && n > 0 ? '+' : 0;
    {   int o = out[0] ? 1 : 0;                        /* a long can have 13 characters with its commas: it fits */
        for (int i = 0; d[i] && o < 23; i++) out[o++] = d[i];
        out[o] = 0;
    }
}

void budget_fill(struct budget_view *v)
{
    long flow = snap_tax - snap_paid;
    QUAD maxv[3] = { roadMaxValue, fireMaxValue, policeMaxValue };
    float pc[3] = { roadPercent, firePercent, policePercent };
    v->year = CityTime >= 48 ? (int)(CityTime / 48) + (int)StartingYear - 1 : 0;   /* taxes are collected at the start of a year: the year before */
    dollars(snap_tax, v->collected, 0);
    dollars(-snap_paid, v->paid, snap_paid != 0);
    dollars(flow, v->flow, 1);
    v->flow_sign = flow < 0 ? -1 : flow > 0 ? 1 : 0;
    dollars(snap_funds + flow, v->current, 0);
    v->tax = CityTax;
    for (int i = 0; i < 3; i++) {
        v->pct[i] = pct_of(pc[i]);
        dollars((long)maxv[i], v->want[i], 0);
        dollars((long)((float)maxv[i] * pc[i]), v->got[i], 0);
    }
    v->autob = autoBudget != 0;
}

static void set_tax(int t)
{
    if (t < 0) t = 0;
    if (t > 20) t = 20;
    CityTax = t;
    drawBudgetWindow();
    Kick();
}

static void set_road(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    roadPercent = (float)p / 100.0f;
    RoadSpend = (roadMaxValue * p) / 100;
    UpdateFundEffects(); Kick();
}

static void set_fire(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    firePercent = (float)p / 100.0f;
    FireSpend = (fireMaxValue * p) / 100;
    UpdateFundEffects(); Kick();
}

static void set_police(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    policePercent = (float)p / 100.0f;
    PoliceSpend = (policeMaxValue * p) / 100;
    UpdateFundEffects(); Kick();
}

void budget_step(void *p, int row, int d)            /* - / + : tax by 1, funds by 5 percent */
{
    if (row == 0) set_tax(CityTax + d);
    else if (row == 1) set_road(pct_of(roadPercent) + 5 * d);
    else if (row == 2) set_fire(pct_of(firePercent) + 5 * d);
    else if (row == 3) set_police(pct_of(policePercent) + 5 * d);
    UpdateBudget(); UpdateBudgetWindow();
    budget_fill((struct budget_view *)p);
}

void budget_close(int keep, int autob)
{
    if (!keep) {
        set_tax(old_tax); set_road(old_road); set_fire(old_fire); set_police(old_police);
        ClearMes(); SendMes(0);
    } else if ((autoBudget != 0) != (autob != 0)) {
        autoBudget = autob ? 1 : 0;
        MustUpdateOptions = 1;
    }
    budget_pending = 0;
    UpdateBudget(); UpdateBudgetWindow();
    Resume();
}
