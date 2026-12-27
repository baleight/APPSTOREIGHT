// calc.c - app Calcolatrice
#include "ipadui.h"
#include "icona.h"
static char c_in[20]; static int c_n, c_op, c_err, c_new = 1; static double c_a, c_b;      // numero in scrittura; operazione in attesa
static const char *const c_lab[20] = {"C", SY_backspace, "%", "÷", "7", "8", "9", "×", "4", "5", "6", "-", "1", "2", "3", "+", "±", "0", ",", "="};
static double c_val(void)
{
    double v = 0, f = 1; const char *p = c_in + (c_in[0] == '-');
    for (; *p && *p != ','; p++) v = v * 10 + (*p - '0');
    if (*p) for (p++; *p; p++) { v = v * 10 + (*p - '0'); f *= 10; }
    return (c_in[0] == '-' ? -v : v) / f;
}
static double c_calc(double a, int op, double b)
{ if (op == 3) { if (b == 0) { c_err = 1; return 0; } return a / b; } return op == 7 ? a * b : op == 11 ? a - b : op == 15 ? a + b : b; }
static void c_key(int k)
{
    const char *l = c_lab[k]; double v = c_new ? c_b : c_val();
    if (c_err && k) return;
    if (k == 0) { c_n = c_in[0] = c_op = c_err = 0; c_a = c_b = 0; c_new = 1; }
    else if ((l[0] >= '0' && l[0] <= '9' && !l[1]) || l[0] == ',') {
        if (c_new) { c_n = 0; c_new = 0; if (!c_op) c_a = 0; }
        if (l[0] == ',') { if (strchr(c_in, ',') && c_n) return; if (!c_n) c_in[c_n++] = '0'; }
        else if (c_n == 1 && c_in[0] == '0') c_n = 0;
        if (c_n < 12) c_in[c_n++] = l[0];
        c_in[c_n] = 0;
    } else if (k == 1) { if (!c_new && c_n) c_in[--c_n] = 0; if (c_n == 1 && c_in[0] == '-') c_in[c_n = 0] = 0; }
    else if (k == 16) { c_b = -v; c_new = 1; }
    else if (k == 2) { c_b = c_op == 11 || c_op == 15 ? c_a * v / 100 : v / 100; c_new = 1; }      // 200 + 10% = 220
    else if (k == 19) { c_b = c_op ? c_calc(c_a, c_op, v) : v; c_op = 0; c_new = 1; }
    else { if (c_op && !c_new) v = c_calc(c_a, c_op, v); c_a = c_b = v; c_op = k; c_new = 1; }
}
static void c_layout(void)
{ int i; for (i = 0; i < 20; i++) add(B_CKEY + i, OX + 232 + i % 4 * 142, OY + 206 + i / 4 * 100, 134, 92, i == 19 || (i % 4 == 3 && i == c_op) ? ST_ACC : i < 3 || i % 4 == 3 ? ST_NORM : ST_KEY, c_lab[i]); }
static void c_draw(void)
{
    char b[40], t[48];
    rrect(OX + 232, OY + 60, 560, 130, 28, C(BOX_HIGH), 256);
    if (c_err) strcpy(b, "Errore"); else if (c_new) c_err = num_fmt(b, c_b); else strcpy(b, c_n ? c_in : "0");
    textr(&f_big, OX + 768, OY + 130, b, C(ON_SURFACE));
    if (c_op && !c_err) { num_fmt(b, c_a); snprintf(t, sizeof t, "%s %s", b, c_lab[c_op]); textr(&f_txt, OX + 768, OY + 82, t, C(ON_SURFACE_VAR)); }
}
int c_show(double v) { c_key(0); c_b = v; go(S_CALC); return 1; }        // da Cerca: il risultato di un conto
static int c_action(int id)
{
    if (id == B_CALC) { go(S_CALC); return 1; }
    if (id < B_CKEY || id >= B_CKEY + 20) return 0;
    c_key(id - B_CKEY); inval_all(); return 1;
}
static const struct ap_word c_words[] = {{B_CALC, "Calcolatrice", "calcolo conti"}, {0}};
APP = {APP_HEAD("calc", "Calcolatrice"), .tile = "Calcolo", .home = B_CALC, .ord = 170, .scr = {S_CALC}, .sym = &ic_calculate, .hue = 20, .layout = c_layout, .draw = c_draw, .action = c_action, .words = c_words};
