// youtube.c - l'app YouTube. La ricerca e i risultati sono pagine preparate dal PC (servizi/tubo.py, nel sistema), che mostra Internet in una scheda loro;
// quando se ne tocca uno il browser lo dice (web.h) e si guarda qui (comune/lettore.h).
#include "ipadui.h"
#include "icona.h"
#define VIDEOBIN PROG("youtube", "video")
#define V_SCR S_VID
#define V_LOCAL 0
#include "comune/lettore.h"
static const char *v_name(char *b, int n) { strlcpy(b, w_title, n); return b; }
static const char *yt_title(char *b, int n) { return w_name(b, n); }
int yt_open(const char *id) { v_open(id); return 1; }
static void yt_leave(int to) { if (to != S_VID) { v_stop(); v_left = 1; w_cmd("B\n"); } }          // anche il browser torna ai risultati
static int yt_back(void) { go(S_WEB); return 1; }
static int yt_action(int id)
{
    int i;
    if (id != B_TUBE) return v_action(id);
    if (!w_pid) { w_edit = v_left = 0; go(S_WEB); w_start(TUBE "/"); }          // la sua scheda, coi risultati che c'erano
    else if ((i = wt_last(1)) >= 0) { wt_show(i); if (!strcmp(wt[i].u, TUBE "/")) { w_cmd("G " TUBE "/\n"); w_load = 1; } }     // magari il PC prima era spento
    else w_visit(TUBE "/");
    return 1;
}
static void yt_close(void) { if (w_pid) wt_drop(1); }
static void yt_lookup(int k, const char *q) { static char u[420]; url_q(u, sizeof u, TUBE "/cerca?q=", q); v_left = 0; w_visit(u); }
static const struct ap_word yt_words[] = {{B_TUBE, "YouTube", "video filmati"}, {0}};
APP = {APP_HEAD("youtube", "YouTube"), .flags = APP_DARK, .home = B_TUBE, .ord = 30, .scr = {S_VID}, .words = yt_words, .seek = {"YouTube"}, .seek_w = {126}, .ev = {&v_ev}, .sym = &ic_play_circle, .hue = 9, .stop = v_stop, .close = yt_close, .leave = yt_leave,
    .layout = v_layout, .draw = v_draw, .title = yt_title, .action = yt_action, .back = yt_back, .touch = v_touch, .turned = v_turned, .tick = v_tick, .reaped = v_reaped, .busy = v_busy, .hush = v_hush, .sleep = v_sleep, .lookup = yt_lookup, .row = v_row};
