// term.h - emulatore di terminale per ipadui: pty, sequenze VT/ANSI, storico.
// Nessuna grafica: ipadui disegna le celle. Righe in un anello di T_NL.
#ifndef TERM_H
#define TERM_H
#ifndef SHELL
#define SHELL "/bin/sh"
#endif
#define T_NL 800                 // righe conservate, schermo compreso
#define T_MC 128                 // colonne massime
// cella: bit 0-15 carattere, 16-19 sfondo, 20-23 testo
#define CELL(ch,fg,bg) ((unsigned)(ch) | (unsigned)(bg)<<16 | (unsigned)(fg)<<20)

static unsigned t_cell[T_NL][T_MC];
static int t_cols = 80, t_rows = 24, t_base;    // t_base: riga assoluta in cima allo schermo
static int t_x, t_y, t_sx, t_sy, t_top, t_bot;  // cursore, cursore salvato, regione di scorrimento
static int t_fg = 7, t_bg, t_bold, t_rev, t_show = 1, t_appkeys;
static int t_d0 = 1 << 20, t_d1 = -1;           // righe dello schermo da ridisegnare
static int t_new;                               // righe finite nello storico dall'ultimo controllo
static int t_fd = -1, t_pid = -1;
static int t_st, t_np, t_par[16], t_priv, t_u, t_un;

static unsigned *t_line(int y) { return t_cell[(t_base + y) % T_NL]; }
static int t_hist(void) { return t_base < T_NL - t_rows ? t_base : T_NL - t_rows; }
static void t_mark(int a, int b) { if (a < t_d0) t_d0 = a; if (b > t_d1) t_d1 = b; }
static void t_blank(unsigned *l, int a, int b) { for (; a < b; a++) l[a] = CELL(' ', 7, t_bg); }
static void t_scroll_up(int a, int b, int n)    // regione [a,b], n righe
{
    int i;
    if (a == 0 && b == t_rows - 1)
        while (n-- > 0) { t_base++; t_new++; t_blank(t_line(b), 0, T_MC); }
    else {
        for (i = a; i + n <= b; i++) memcpy(t_line(i), t_line(i + n), sizeof t_cell[0]);
        for (; i <= b; i++) t_blank(t_line(i), 0, T_MC);
    }
    t_mark(a, b);
}
static void t_scroll_down(int a, int b, int n)
{
    int i;
    for (i = b; i - n >= a; i--) memcpy(t_line(i), t_line(i - n), sizeof t_cell[0]);
    for (; i >= a; i--) t_blank(t_line(i), 0, T_MC);
    t_mark(a, b);
}
static void t_reset(void)
{
    int i;
    t_fg = 7; t_bg = t_bold = t_rev = t_x = t_y = t_sx = t_sy = t_top = t_st = t_un = t_appkeys = 0;
    t_show = 1; t_bot = t_rows - 1;
    for (i = 0; i < t_rows; i++) t_blank(t_line(i), 0, T_MC);
    t_mark(0, t_rows - 1);
}
static void t_clear_all(void) { t_base = 0; t_new = 0; t_reset(); }
static void t_resize(int cols, int rows)
{
    int i;
    struct { unsigned short r, c, x, y; } ws;
    if (cols > T_MC) cols = T_MC;
    if (rows < t_rows) { while (t_y >= rows) { t_base++; t_y--; } }
    else {                                      // si allarga: riprende righe dallo storico
        int back = rows - t_rows;
        if (back > t_hist()) back = t_hist();
        if (back > T_NL - rows) back = T_NL - rows;
        t_base -= back; t_y += back;
        for (i = t_rows + back; i < rows; i++) t_blank(t_line(i), 0, T_MC);
    }
    t_cols = cols; t_rows = rows; t_top = 0; t_bot = rows - 1;
    if (t_x >= cols) t_x = cols - 1;
    if (t_sy >= rows) t_sy = rows - 1;
    if (t_sx >= cols) t_sx = cols - 1;
    t_mark(0, rows - 1);
    ws.r = rows; ws.c = cols; ws.x = ws.y = 0;
    if (t_fd >= 0) ioctl(t_fd, TIOCSWINSZ, &ws);
}
static void t_lf(void)
{
    if (t_y == t_bot) t_scroll_up(t_top, t_bot, 1);
    else if (t_y < t_rows - 1) t_y++;
}
static void t_put(int c)
{
    int fg = t_fg, bg = t_bg;
    if (t_bold && fg < 8) fg += 8;
    if (t_rev) { int k = fg; fg = bg; bg = k; }
    if (t_x >= t_cols) { t_x = 0; t_mark(t_y, t_y); t_lf(); }
    t_line(t_y)[t_x++] = CELL(c, fg, bg);
}
static void t_send(const char *s, int n)
{
    while (t_fd >= 0 && n > 0) { int r = write(t_fd, s, n); if (r <= 0) break; s += r; n -= r; }
}
static int t_clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static void t_csi(int c)
{
    int n = t_par[0] ? t_par[0] : 1, i;
    unsigned *l = t_line(t_y);
    switch (c) {
    case 'A': t_y = t_clamp(t_y - n, 0, t_rows - 1); break;
    case 'B': case 'e': t_y = t_clamp(t_y + n, 0, t_rows - 1); break;
    case 'C': case 'a': t_x = t_clamp(t_x + n, 0, t_cols - 1); break;
    case 'D': t_x = t_clamp(t_x - n, 0, t_cols - 1); break;
    case 'E': t_x = 0; t_y = t_clamp(t_y + n, 0, t_rows - 1); break;
    case 'F': t_x = 0; t_y = t_clamp(t_y - n, 0, t_rows - 1); break;
    case 'G': case '`': t_x = t_clamp(n - 1, 0, t_cols - 1); break;
    case 'd': t_y = t_clamp(n - 1, 0, t_rows - 1); break;
    case 'H': case 'f':
        t_y = t_clamp(n - 1, 0, t_rows - 1);
        t_x = t_clamp((t_par[1] ? t_par[1] : 1) - 1, 0, t_cols - 1); break;
    case 'J':
        if (t_par[0] == 0) { t_blank(l, t_clamp(t_x, 0, T_MC), T_MC); for (i = t_y + 1; i < t_rows; i++) t_blank(t_line(i), 0, T_MC); }
        else if (t_par[0] == 1) { for (i = 0; i < t_y; i++) t_blank(t_line(i), 0, T_MC); t_blank(l, 0, t_clamp(t_x + 1, 0, T_MC)); }
        else for (i = 0; i < t_rows; i++) t_blank(t_line(i), 0, T_MC);
        t_mark(0, t_rows - 1); break;
    case 'K':
        if (t_par[0] == 0) t_blank(l, t_x, T_MC);
        else if (t_par[0] == 1) t_blank(l, 0, t_clamp(t_x + 1, 0, T_MC));
        else t_blank(l, 0, T_MC);
        break;
    case 'L': case 'M':
        if (t_y < t_top || t_y > t_bot) break;
        n = t_clamp(n, 1, t_bot - t_y + 1);
        if (c == 'L') t_scroll_down(t_y, t_bot, n);
        else {                                  // non deve finire nello storico
            for (i = t_y; i + n <= t_bot; i++) memcpy(t_line(i), t_line(i + n), sizeof t_cell[0]);
            for (; i <= t_bot; i++) t_blank(t_line(i), 0, T_MC);
            t_mark(t_y, t_bot);
        }
        break;
    case 'P': if (t_x >= t_cols) break; n = t_clamp(n, 1, t_cols - t_x);
        for (i = t_x; i + n < t_cols; i++) l[i] = l[i + n];
        t_blank(l, i, t_cols); break;
    case '@': if (t_x >= t_cols) break; n = t_clamp(n, 1, t_cols - t_x);
        for (i = t_cols - 1; i - n >= t_x; i--) l[i] = l[i - n];
        t_blank(l, t_x, t_x + n); break;
    case 'X': t_blank(l, t_clamp(t_x, 0, t_cols), t_clamp(t_x + n, 0, t_cols)); break;
    case 'S': t_scroll_up(t_top, t_bot, t_clamp(n, 1, t_bot - t_top + 1)); break;
    case 'T': t_scroll_down(t_top, t_bot, t_clamp(n, 1, t_bot - t_top + 1)); break;
    case 'r':
        t_top = t_clamp(n - 1, 0, t_rows - 1);
        t_bot = t_par[1] ? t_clamp(t_par[1] - 1, 0, t_rows - 1) : t_rows - 1;
        if (t_top >= t_bot) { t_top = 0; t_bot = t_rows - 1; }
        t_x = t_y = 0; break;
    case 's': t_sx = t_x; t_sy = t_y; break;
    case 'u': t_x = t_sx; t_y = t_sy; break;
    case 'n':
        if (t_par[0] == 6) { char b[32]; int k = snprintf(b, sizeof b, "\033[%d;%dR", t_y + 1, t_clamp(t_x + 1, 1, t_cols)); t_send(b, k); }
        break;
    case 'c': if (!t_priv) t_send("\033[?6c", 5); break;
    case 'h': case 'l':
        if (t_priv == '?')
            for (i = 0; i <= t_np; i++) {
                if (t_par[i] == 25) t_show = c == 'h';
                if (t_par[i] == 1) t_appkeys = c == 'h';
                if (t_par[i] == 1049 || t_par[i] == 47) { t_bg = 0; t_x = t_y = 0; t_par[0] = 2; t_priv = 0; t_csi('J'); break; }
            }
        break;
    case 'm':
        for (i = 0; i <= t_np; i++) {
            int p = t_par[i];
            if (p == 0) { t_fg = 7; t_bg = t_bold = t_rev = 0; }
            else if (p == 1) t_bold = 1;
            else if (p == 22) t_bold = 0;
            else if (p == 7) t_rev = 1;
            else if (p == 27) t_rev = 0;
            else if (p >= 30 && p <= 37) t_fg = p - 30;
            else if (p == 39) t_fg = 7;
            else if (p >= 40 && p <= 47) t_bg = p - 40;
            else if (p == 49) t_bg = 0;
            else if (p >= 90 && p <= 97) t_fg = p - 82;
            else if (p >= 100 && p <= 107) t_bg = p - 92;
            else if ((p == 38 || p == 48) && i + 1 <= t_np) i += t_par[i + 1] == 5 ? 2 : 4;   // 256 colori: ignorati
        }
        break;
    }
}
static void t_feed(const unsigned char *s, int n)
{
    int oy;
    while (n-- > 0) {
        int c = *s++;
        oy = t_y; t_mark(oy, oy);
        if (t_st == 0 && t_un) {                    // seguito UTF-8
            if ((c & 0xC0) == 0x80) { t_u = t_u << 6 | (c & 63); if (!--t_un) t_put(t_u < 0x10000 ? t_u : '?'); goto next; }
            t_un = 0;
        }
        if (c == 0x18 || c == 0x1a) t_st = 0;
        else if (c == 0x1b) t_st = t_st == 3 ? 4 : 1;
        else if (t_st == 3) { if (c == 7) t_st = 0; }   // OSC: ignorata fino a BEL o ESC barra
        else if (t_st == 4) t_st = 0;
        else if (c < 32) {
            if (c == '\n' || c == 11 || c == 12) t_lf();
            else if (c == '\r') t_x = 0;
            else if (c == '\b') { if (t_x >= t_cols) t_x = t_cols - 1; if (t_x) t_x--; }
            else if (c == '\t') { t_x = (t_x | 7) + 1; if (t_x >= t_cols) t_x = t_cols - 1; }
        }
        else if (t_st == 0) {
            if (c < 127) t_put(c);
            else if (c >= 0xC2 && c < 0xE0) { t_u = c & 31; t_un = 1; }
            else if (c >= 0xE0 && c < 0xF0) { t_u = c & 15; t_un = 2; }
            else if (c >= 0xF0 && c < 0xF5) { t_u = c & 7; t_un = 3; }
        }
        else if (t_st == 1) {
            t_st = 0;
            if (c == '[') { t_st = 2; t_np = t_priv = 0; memset(t_par, 0, sizeof t_par); }
            else if (c == ']' || c == 'P' || c == '_' || c == '^') t_st = 3;
            else if (c == '(' || c == ')' || c == '#' || c == '%') t_st = 5;
            else if (c == '7') { t_sx = t_x; t_sy = t_y; }
            else if (c == '8') { t_x = t_sx; t_y = t_sy; }
            else if (c == 'D') t_lf();
            else if (c == 'E') { t_x = 0; t_lf(); }
            else if (c == 'M') { if (t_y == t_top) t_scroll_down(t_top, t_bot, 1); else if (t_y) t_y--; }
            else if (c == 'c') t_reset();
        }
        else if (t_st == 5) t_st = 0;
        else if (t_st == 2) {
            if (c >= '0' && c <= '9') { if (t_par[t_np] < 10000) t_par[t_np] = t_par[t_np] * 10 + c - '0'; }
            else if (c == ';' || c == ':') { if (t_np < 15) t_np++; }
            else if (c >= '<' && c <= '?') t_priv = c;
            else if (c >= 0x40) { t_st = 0; t_csi(c); }
        }
next:
        t_mark(t_y, t_y);
    }
}
// SIGPIPE: ignorato dall'interfaccia (rispondere a un lettore gia' uscito non deve chiuderla), normale nei programmi lanciati.
static int t_spawn(void)
{
    int m = open("/dev/ptmx", O_RDWR | O_NOCTTY | O_CLOEXEC), n = 0, z = 0, pid;
    char path[32];
    if (m < 0) return -1;
    if (ioctl(m, TIOCSPTLCK, &z) < 0 || ioctl(m, TIOCGPTN, &n) < 0) { close(m); return -1; }
    snprintf(path, sizeof path, "/dev/pts/%d", n);
    pid = fork();
    if (pid < 0) { close(m); return -1; }
    if (!pid) {
        static char *av[] = {(char *)"sh", 0};
        static char *ev[] = {(char *)"TERM=linux", (char *)"HOME=/", (char *)"PATH=/bin:/sbin:/usr/bin:/usr/sbin",
                             (char *)"PS1=ipad:$PWD# ", 0};
        int s;
        setsid();
        s = open(path, O_RDWR);                 // diventa il terminale di controllo
        if (s < 0) _exit(126);
        dup2(s, 0); dup2(s, 1); dup2(s, 2);
        if (s > 2) close(s);
        chdir("/");
        pipe_sig(0);
        execve(SHELL, av, ev);
        _exit(127);
    }
    t_fd = m; t_pid = pid;
    t_resize(t_cols, t_rows);
    return 0;
}
// Legge cio' che la shell ha scritto. Ritorna 1 se e' arrivato qualcosa, -1 se la shell e' finita.
static int t_pump(void)
{
    static unsigned char b[4096];
    int k, got = 0;
    for (k = 0; k < 8; k++) {
        struct pollfd p = {t_fd, POLLIN, 0};
        int r;
        if (t_fd < 0 || poll(&p, 1, 0) <= 0) break;
        r = read(t_fd, b, sizeof b);
        if (r <= 0) {
            close(t_fd); t_fd = -1;
            kill(t_pid, SIGHUP);
            return -1;
        }
        t_feed(b, r); got = 1;
    }
    return got;
}
#endif
