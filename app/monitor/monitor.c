// monitor.c - app Monitor: processore, memoria, rete e memoria interna negli ultimi due minuti; i processi, che si possono chiudere.
#include "ipadui.h"
#include "icona.h"
#define NS 120                                  // campioni dei grafici (1 al secondo)
static unsigned char h_cpu[NS], h_ram[NS]; static unsigned h_net[NS];
#define MAXP 256
static struct proc P[MAXP]; static int np, nkern, sel_pid, sort_by; static unsigned long sel_start;
static struct scroll sc_proc = {.dir = -1}; static int kill_pid, kill_n, list_due; static unsigned long kill_start; static long sec_t;
static int proc_before(const struct proc *a, const struct proc *b)
{
    if (sort_by == 0 && a->cpu != b->cpu) return a->cpu > b->cpu;
    if (sort_by == 1 && a->rss != b->rss) return a->rss > b->rss;
    return a->pid < b->pid;
}
static void scan_procs(void)
{
    // CPU%: tick del processo / tick totali, sullo STESSO intervallo, quello dall'ultimo riferimento (anche minuti,
    // riaprendo il Monitor). A meno di mezzo secondo dal riferimento restano i valori di prima.
    static struct proc O[MAXP]; static unsigned long all0; static char sb[4096]; struct dirent de, *r; int i, j, no = np, fresh;
    unsigned long all, dt;
    DIR *d = opendir(PROCDIR);
    if (!d) return;
    sb[0] = 0; rdfile(PROCDIR "/stat", sb, sizeof sb); all = cpu_ticks(sb); dt = all - all0; fresh = !all0 || dt >= 50;
    memcpy(O, P, sizeof(P[0]) * np); np = nkern = 0;
    while (np < MAXP && !readdir_r(d, &de, &r) && r) {
        struct proc p;
        if (de.d_name[0] < '1' || de.d_name[0] > '9' || parse_stat(atoi(de.d_name), &p)) continue;
        if (p.pid == 2 || p.ppid == 2) { nkern++; continue; }     // thread del kernel: solo contati
        p.cpu = 0;
        for (i = 0; i < no; i++) if (O[i].pid == p.pid && O[i].start == p.start) {
            if (!fresh) { p.cpu = O[i].cpu; p.tick = O[i].tick; }
            else if (dt) p.cpu = imin(100, (p.tick - O[i].tick) * 100 / dt);
            break; }
        for (j = np++; j > 0 && proc_before(&p, &P[j-1]); j--) P[j] = P[j-1];
        P[j] = p;
    }
    closedir(d);
    if (fresh) all0 = all;
}
static struct proc *sel(void) { int i; for (i = 0; i < np; i++) if (P[i].pid == sel_pid && P[i].start == sel_start) return P + i; return 0; }
// Perche' un processo non si puo' chiudere (0 = si puo').
static const char *protected(const struct proc *p)
{
    if (p->pid == 1 || !strcmp(p->name, "init")) return "tiene acceso il sistema";
    if (p->pid == getpid()) return "è questa interfaccia";
    if (!strcmp(p->name, "memo") || !strcmp(p->name, "memoria")) return "salva i documenti";
    if (!strcmp(p->name, "tcpsvd")) return "serve per telnet dal PC";
    return 0;
}
static void graph(int x, int y, int w, int h, unsigned c, const unsigned char *v8, const unsigned *v32, unsigned max)
{
    int i, py = -1, sh = 0;
    while (max >> sh > 0xffff) sh++;            // evita divisioni a 64 bit
    for (i = 0; i < 3; i++) line(x, y + h * i / 3, w);
    for (i = 0; i < w; i++) {                   // interpolazione tra i campioni
        int t = i * (NS - 1) * 16 / (w - 1), k = imin(t / 16, NS - 2), fr = t - k * 16;
        unsigned a = v8 ? v8[k] : v32[k], b = v8 ? v8[k+1] : v32[k+1];
        int v = ((a >> sh) * (16 - fr) + (b >> sh) * fr) * (h - 2) / 16 / (max >> sh), yy = y + h - 2 - v;
        if (py < 0) py = yy;
        fill_a(x + i, yy, 1, y + h - yy, c, 60);
        fill(x + i, imin(yy, py), 1, iabs(yy - py) + 2, c);
        py = yy;
    }
}
#define ROWH 48
#define PLX (PORT ? 16 : 420)                   // lista processi
#define PLT (PORT ? 374 : TOPH + 12)
#define PLY (PLT + 64)
#define PLW (PORT ? 736 : 588)
#define PLH (PORT ? 470 : 528)
// Memoria interna: le parti di iOS e di Linux (RUNDIR/nand.parti: MB MB, lo scrive /bin/archivio) e l'archivio dei documenti,
// che /bin/memo tiene in blocchi di riserva della NAND (RUNDIR/memoria.stato: ESITO BYTE_USATI BYTE_TOTALI)
static void draw_mem(int x0, int y)
{
    const unsigned pc[2] = {C(OUTLINE), C(PRIMARY)}; static const char *pn[2] = {"iOS", "Linux"};
    char b[96], e[16] = ""; unsigned long u = 0, t = 0, p[2] = {0, 0}, g; int i, x = x0, w; char r[64] = "", *q;
    if (rdfile(RUNDIR "/memoria.stato", r, sizeof r) > 0 && (q = strchr(r, ' '))) {
        *q++ = 0; strlcpy(e, r, sizeof e); u = num(q); if ((q = strchr(q, ' '))) t = num(q + 1);
    }
    if (rdfile(RUNDIR "/nand.parti", b, sizeof b) > 2) { p[0] = num(b); p[1] = num(skip(b, 1)); }
    if (p[0] >= 1024 && p[1] >= 64) {
        for (g = 8; g * 1000 < p[0] + p[1]; g *= 2) ;
        snprintf(b, sizeof b, "%lu GB", g); textr(&f_txt, x + 360, y + 12, b, C(ON_SURFACE_VAR));
        for (i = 0; i < 2; i++) {
            w = i ? x0 + 360 - x : 360 * (p[0] / 64) / ((p[0] + p[1]) / 64);
            rrect(x, y + 46, w - (i ? 0 : 4), 14, 7, pc[i], 256); x += w;
            if (p[i] < 1024) snprintf(b, sizeof b, "%s %lu MB", pn[i], p[i]); else snprintf(b, sizeof b, "%s %lu GB", pn[i], (p[i] + 512) >> 10);
            rrect(x0 + i * 120, y + 71, 10, 10, 5, pc[i], 256); text(&f_small, x0 + 16 + i * 120, y + 66, b, C(ON_SURFACE_VAR));
        }
    }
    if (!e[0] || t < 1024) { text(&f_small, x0, y + 98, "Documenti: solo in RAM", C(WARN)); return; }
    if (u < 1048576) snprintf(b, sizeof b, "Documenti: %lu KB di %lu MB", (u + 1023) / 1024, t >> 20);
    else snprintf(b, sizeof b, "Documenti: %lu,%lu di %lu MB", u >> 20, (u & 1048575) * 10 >> 20, t >> 20);
    text(&f_small, x0, y + 95, b, C(ON_SURFACE));
    i = !strcmp(e, "ok"); textr(&f_small, x0 + 360, y + 95, i ? "salvati" : !strcmp(e, "salvo") ? "salvo..." : !strcmp(e, "pieno") ? "spazio finito" : "errore", i ? C(GOOD) : C(WARN));
    w = imin(1000, (int)(u / 1024 * 1000 / (t / 1024))); gauge(x0, y + 126, 360, u ? imax(1, w) : 0, w > 890 ? C(WARN_BAR) : C(PRIMARY));
}
static void draw_mon(void)
{
    int i, y; char b[64], r1[24], r2[24]; unsigned m = 1024;
    static const char *nm[4] = {"CPU", "RAM", "Rete USB", "Memoria interna"}, *const ns[4] = {SY_developer_board, SY_memory, SY_usb, SY_hard_drive};
    for (i = 0; i < NS; i++) if (h_net[i] > m) m = h_net[i];
    for (i = 0; i < 4; i++) {
        int x = PORT ? 12 + i % 2 * 384 : 28, m0 = PORT ? 8 : 16;
        y = TOPH + 12 + (PORT ? i / 2 : i) * 163;
        card(x - m0, y, 360 + 2 * m0, 155); sym(x, y + 10, ns[i], C(ACCENT)); text(&f_lab, x + 32, y + 12, nm[i], C(ON_SURFACE));
        if (i == 3) { draw_mem(x, y); break; }
        if (i == 0) { snprintf(b, sizeof b, "%d%%", cpu_pct); graph(x, y + 46, 360, 96, C(ACCENT), h_cpu, 0, 100); }
        if (i == 1) { snprintf(b, sizeof b, "%lu di %lu MB", mem_used / 1024, mem_tot / 1024); graph(x, y + 46, 360, 96, C(TERTIARY), h_ram, 0, 100); }
        if (i == 2) { rate(r1, sizeof r1, net_rx); rate(r2, sizeof r2, net_tx); snprintf(b, sizeof b, "Scarica %s   Invia %s", r1, r2); graph(x, y + 46, 360, 96, C(GOOD), 0, h_net, m); }
        textr(i == 2 ? &f_small : &f_txt, x + 360, y + (i == 2 ? 14 : 12), b, C(ON_SURFACE_VAR));
    }
    card(PLX - 4, PLT, PLW + 8, PLH + 116);
    text(&f_lab, PLX + 16, PLT + 20, "Processo", C(ON_SURFACE)); textr(&f_lab, PLX + PLW - 258, PLT + 20, "PID", sort_by == 2 ? C(ACCENT) : C(ON_SURFACE));
    textr(&f_lab, PLX + PLW - 148, PLT + 20, "CPU", sort_by == 0 ? C(ACCENT) : C(ON_SURFACE)); textr(&f_lab, PLX + PLW - 28, PLT + 20, "RAM", sort_by == 1 ? C(ACCENT) : C(ON_SURFACE));
    snprintf(b, sizeof b, "%d processi, più %d thread del kernel", np, nkern); text(&f_small, PLX + 16, PLY + PLH + 16, b, C(ON_SURFACE_VAR));
    {   int sy0 = cy0, sy1 = cy1; cy0 = imax(cy0, PLY); cy1 = imin(cy1, PLY + PLH);    // le righe non escono dalla lista
        for (i = 0; i < np; i++) {
            struct proc *p = P + i; int s = p->pid == sel_pid && p->start == sel_start; unsigned c = s ? C(ON_PRIMARY_BOX) : C(ON_SURFACE);
            y = PLY + i * ROWH - sc_proc.pos;
            if (y >= cy1 || y + ROWH <= cy0) continue;
            if (s) rrect(PLX + 4, y + 2, PLW - 18, ROWH - 4, 12, C(PRIMARY_BOX), 256); else { veil(B_ROW + i, PLX + 4, y + 2, PLW - 18, ROWH - 4, 12); line(PLX + 16, y + ROWH - 1, PLW - 42); }
            text(&f_txt, PLX + 16, y + 13, p->name, protected(p) && !s ? C(ON_SURFACE_VAR) : c);
            snprintf(b, sizeof b, "%d", p->pid); textr(&f_txt, PLX + PLW - 258, y + 13, b, c);
            snprintf(b, sizeof b, "%d%%", p->cpu); textr(&f_txt, PLX + PLW - 148, y + 13, b, p->cpu >= 50 && !s ? C(WARN) : c);
            if (p->rss) { if (p->rss < 1024) snprintf(b, sizeof b, "%lu KB", p->rss); else snprintf(b, sizeof b, "%lu,%lu MB", p->rss / 1024, p->rss % 1024 * 10 / 1024); textr(&f_txt, PLX + PLW - 28, y + 13, b, c); }
        }
        cy0 = sy0; cy1 = sy1; }
    bar(&sc_proc);
}
static void mo_layout(void)
{
    int i;
    static const char *sl[3] = {SY_swap_vert " Ordina: CPU", SY_swap_vert " Ordina: RAM", SY_swap_vert " Ordina: PID"};
    nav(B_SORT, 680, 170, ST_TXT, sl[sort_by]);
    nav(B_KILL, 858, 158, sel() ? ST_RED : ST_DIS, SY_cancel " Termina");
    sc_proc.x = PLX; sc_proc.y = PLY; sc_proc.w = PLW; sc_proc.h = PLH;
    sc_proc.max = imax(0, np * ROWH - PLH); if (sc_proc.pos > sc_proc.max) sc_proc.pos = sc_proc.max;
    for (i = 0; i < np; i++) {              // solo la parte visibile di ogni riga
        int a = PLY + i * ROWH - sc_proc.pos, b = imin(a + ROWH, PLY + PLH); a = imax(a, PLY);
        if (b > a) add(B_ROW + i, PLX, a, PLW, b - a, ST_ROW, 0);
    }
}
static int mo_action(int id)
{
    struct proc *p; int i;
    if (id >= B_ROW) {
        if (scr != S_MON) return 0;
        i = id - B_ROW;
        if (i < np) { if (sel_pid == P[i].pid) sel_pid = 0; else { sel_pid = P[i].pid; sel_start = P[i].start; } }
        inval(PLX, PLY, PLW, PLH); inval_btn(B_KILL); return 1;
    }
    switch (id) {
    case B_MON: go(S_MON); break;
    case B_SORT: sort_by = (sort_by + 1) % 3; scan_procs(); sc_proc.pos = 0; inval_all(); break;
    case B_KILL:
        if (!(p = sel())) break;
        if (protected(p)) { ask(0, "Non si può chiudere", 0, 0, 0); snprintf(dlg.l2, sizeof dlg.l2, "%s (%d) %s.", p->name, p->pid, protected(p)); }
        else {
            int again = kill_pid == p->pid && kill_start == p->start;       // gia' chiesto con le buone
            if (!again) { kill_pid = p->pid; kill_start = p->start; kill_n = 0; }
            ask(B_KILL, again && kill_n ? "Forzare la chiusura?" : "Terminare il processo?", "I dati non salvati andranno persi.", again && kill_n ? "Forza" : "Termina", 1);
            snprintf(dlg.l2, sizeof dlg.l2, "%s (PID %d)", p->name, p->pid);
        }
        break;
    default: return 0;
    }
    return 1;
}
static int mo_confirm(int act)
{
    int i; char b[96]; struct proc q;
    if (act != B_KILL) return 0;
    if (parse_stat(kill_pid, &q) || q.start != kill_start) { say("Il processo era già terminato"); return 1; }   // PID riusato
    i = KILL(kill_pid, kill_n ? SIGKILL : SIGTERM);
    snprintf(b, sizeof b, i ? "Impossibile chiudere %s" : kill_n ? "%s chiuso a forza" : "Richiesta di chiusura inviata a %s", q.name);
    kill_n++; say(b);
    return 1;
}
static struct scroll *mo_scroller(void) { return &sc_proc; }
static void mo_enter(int from) { sc_proc.v = 0; scan_procs(); sel_pid = 0; }
static void mo_turned(void) { sc_proc.v = 0; }
static void mo_sleep(int on) { if (!on) sc_proc.v = 0; }
static void mo_second(void)
{
    memmove(h_cpu, h_cpu + 1, NS - 1); h_cpu[NS-1] = cpu_pct;
    memmove(h_ram, h_ram + 1, NS - 1); h_ram[NS-1] = ram_pct;
    memmove(h_net, h_net + 1, (NS - 1) * sizeof h_net[0]); h_net[NS-1] = net_rx + net_tx;
    if (scr == S_MON) { if (PORT) inval(0, TOPH, W, PLT - TOPH); else inval(12, TOPH + 12, 392, 648); list_due = 1; sec_t = t_ms; }
}
static void mo_tick(void)                       // l'elenco mezzo secondo dopo i grafici: due pause brevi invece di una lunga
{
    if (!list_due || t_ms - sec_t < 500) return;
    list_due = 0;
    if (scr == S_MON && !tdown && !sc_proc.v) { scan_procs(); inval(PLX - 4, PLT, PLW + 8, PLH + 116); nav_inval(858, 158); }
}
static const struct ap_word mo_words[] = {{B_MON, "Monitor", "processi memoria processore"}, {0}};
APP = {APP_HEAD("monitor", "Monitor"), .home = B_MON, .ord = 220, .scr = {S_MON}, .words = mo_words, .sym = &ic_monitor_heart, .hue = 22, .enter = mo_enter, .layout = mo_layout, .draw = draw_mon, .action = mo_action, .confirm = mo_confirm,
    .scroller = mo_scroller, .turned = mo_turned, .tick = mo_tick, .second = mo_second, .sleep = mo_sleep};
