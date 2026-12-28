// libri.c - l'app Libri. Testi .txt (un capoverso per riga, "# " davanti ai titoli), EPUB (diventano testi cosi' aprendoli) e PDF: il file
// stesso, che disegna PDFBIN (../../pdf/pdf.c, con MuPDF), o una cartella .pagine di immagini, che decodifica FOTOBIN. Si cerca in
// /archivio/Libri, in /documenti/Libri e, per PDF ed EPUB, in /documenti; il segno di ogni libro resta in DOCDIR/.letture. Si legge nel
// lettore del sistema (leggi.h). La Biblioteca (S_LIB) cerca i libri gratuiti di Project Gutenberg e li mette in DOCDIR/Libri.
#include "ipadui.h"
#include "icona.h"
#include "comune/gabbia.h"
#define PDFBIN PROG("libri", "pdf")
#define FOTOBIN PROG("libri", "foto")
#define SR_APP "libri"
#define SR_SYM SY_library_books
#include "comune/ricerca.h"
#define LI_MAX 200
#define PDF_MAX 2000
#define LI_MARKS DOCDIR "/.letture"
#ifdef UI_TEST                                  // la guida, sempre in fondo all'elenco (rootfs-overlay/etc)
#define LI_GUIDE RUNDIR "/Guida.txt"
#else
#define LI_GUIDE "/etc/Guida.txt"
#endif
#define LI_DIR RUNDIR "/lettura"                // qui scrivono i programmi che aprono i libri: altrove non possono
#define BL_Y (TOPH + 56)                        // elenco dei libri
#define BL_H (NAVY - BL_Y - 10)
#define BL_ROW 72
#define LI_ON (scr == S_READ && rd_from == S_BOOKS)     // si sta leggendo un libro
static struct book { char path[200]; char pdf; short perc; } LI[LI_MAX]; static int li_n, li_del;       // pdf: 1 una cartella .pagine, 2 un file PDF, 3 un EPUB; li_del: si sta scegliendo che cosa eliminare
static struct scroll sc_li = {.dir = -1};
static char li_path[200]; static int li_pdf, li_txt;    // il libro aperto; li_txt: di un PDF si legge il testo
static char pdf_n[PDF_MAX][16]; static int li_pid, li_in = -1, li_ev = -1, li_pw; static unsigned *li_px; static int li_fr[2][4];
static void li_load(const char *p, int page);

// ---------------------------------------------------------- segni
static char li_mk[16384];
static int li_get(const char *path, int *total)
{
    char *l, *e; const char *q;
    rdfile(LI_MARKS, li_mk, sizeof li_mk);
    for (l = li_mk; *l; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        q = skip(l, 2); if (!strcmp(q, path)) { *total = atoi(skip(l, 1)); return atoi(l); }
    }
    *total = 0; return 0;
}
static void li_put(const char *path, int pos, int total)
{
    static char o[16384]; int n = total ? snprintf(o, sizeof o, "%d %d %s\n", pos, total, path) : 0; char *l, *e; const char *q;     // total 0: si toglie
    rdfile(LI_MARKS, li_mk, sizeof li_mk);
    for (l = li_mk; *l && n < 14000; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        q = skip(l, 2); if (*q && strcmp(q, path)) n += snprintf(o + n, sizeof o - n, "%s\n", l);
    }
    put_file(LI_MARKS, o, n);
}
static int li_keeps(const char *p) { return in_dir(p, DOCDIR) || in_dir(p, ARCDIR) || !strcmp(p, LI_GUIDE); }
static void li_save(void)
{
    int p, t, ot;
    if (!LI_ON || !bk_live() || !bk_np || li_txt || !li_keeps(li_path)) return;      // allegati e file scaricati, se non si salvano, non lasciano segni
    p = bk_img ? bk_page : bk_pg[bk_page]; t = bk_img ? bk_np : bk_len;
    if (li_get(li_path, &ot) != p || ot != t) li_put(li_path, p, t);     // niente scritture inutili nella memoria interna
}

// ---------------------------------------------------------- elenco
static int li_mine(const char *p) { return in_dir(p, DOCDIR); }       // scaricato dalla Biblioteca; quelli dell'archivio sono in sola lettura
static const char *li_author(char *t)           // "Titolo - Autore" si divide in due
{
    char *e, *a = 0;
    for (e = t; (e = strstr(e, " - ")); e += 3) a = e;
    if (!a) return 0;
    *a = 0; return a + 3;
}
static void li_walk(const char *dir, int depth)
{
    struct dirent de, *r; struct stat st; DIR *d = opendir(dir); char p[420]; int i, pdf;
    if (!d) return;
    while (li_n < LI_MAX && !readdir_r(d, &de, &r) && r) {
        if (de.d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", dir, de.d_name);
        if (stat(p, &st) || strlen(p) >= sizeof LI[0].path) continue;
        pdf = S_ISDIR(st.st_mode) ? ends(de.d_name, ".pagine") : is_ext(de.d_name, ".pdf") && exists(PDFBIN) ? 2 : is_ext(de.d_name, ".epub") ? 3 : 0;
        if (S_ISDIR(st.st_mode) && (!pdf || depth < 0)) { if (depth > 0) li_walk(p, depth - 1); continue; }
        if (!pdf && (depth < 0 || !ends(de.d_name, ".txt"))) continue;       // depth -1: solo PDF ed EPUB, senza sottocartelle
        for (i = li_n++; i > 0 && strcmp(base(LI[i-1].path), de.d_name) > 0; i--) LI[i] = LI[i-1];
        strcpy(LI[i].path, p); LI[i].pdf = pdf; LI[i].perc = -1;
    }
    closedir(d);
}
static void li_list(void)
{
    int i, p, t;
    li_n = 0; li_walk(ARCDIR "/Libri", 1); li_walk(ARCDIR "/libri", 1); li_walk(DOCDIR "/Libri", 1); li_walk(DOCDIR, -1);
    if (li_n == LI_MAX) li_n--;
    if (exists(LI_GUIDE)) { strcpy(LI[li_n].path, LI_GUIDE); LI[li_n].pdf = 0; LI[li_n++].perc = -1; }
    for (i = 0; i < li_n; i++) { p = li_get(LI[i].path, &t); if (t > 0) LI[i].perc = LI[i].pdf && LI[i].pdf < 3 ? (p + 1) * 100 / t : p / (t / 100 + 1); }
    sc_li.pos = sc_li.v = 0;
}


// ---------------------------------------------------------- pagine dei PDF
static void li_close(void)
{
    if (li_pid) kill(li_pid, SIGTERM); li_pid = 0; if (li_in >= 0) close(li_in); if (li_ev >= 0) close(li_ev); li_in = li_ev = -1;
    if (li_px) { my_syscall2(__NR_munmap, li_px, PG_AREA * 8); li_px = 0; unlink(RUNDIR "/libro.fb"); }
    if (scr == S_READ && rd_from == S_BOOKS) zm_free();
}
static int li_prog(void)
{
    static char *av[] = {0, 0}, *ev[] = {(char *)"NSIPAD_SHM=" RUNDIR "/libro.fb", (char *)"GABBIA=lettura", 0}; int fd; long p;
    if (li_pid) return 1;
    gb_cart(LI_DIR, GB_LETT, 0);
    av[0] = (char *)(li_pdf == 2 ? PDFBIN : FOTOBIN);
    if (!li_px && (fd = gb_apri(RUNDIR "/libro.fb", GB_LETT)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 8)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 8, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) li_px = (unsigned *)p; }
        close(fd);
    }
    if (!li_px || !exists(av[0]) || !(li_pid = spawn(av, ev, RUNDIR "/libro.log", &li_in, &li_ev))) { li_pid = 0; say("Il lettore delle pagine non è disponibile"); return 0; }
    my_syscall3(__NR_fcntl, li_in, F_SETFL, 0);
    return 1;
}
static void li_ppath(char *o, int n, int i) { if (li_pdf == 2) snprintf(o, n, "%s#%d", li_path, i); else snprintf(o, n, "%s/%s", li_path, pdf_n[i]); }
static void li_show(void)
{
    char c[1200], p[300]; int n, k = BK_COLS, i;
    if (!bk_np) return;                         // il PDF si sta ancora aprendo
    if (!li_prog()) return;
    bk_page -= bk_page % k; li_pw = 0; li_fr[0][2] = li_fr[1][2] = 0; zm_reset();
    n = snprintf(c, sizeof c, "C %d %d\n", W, PG_H);
    for (i = 0; i < k && bk_page + i < bk_np; i++) { li_ppath(p, sizeof p, bk_page + i); n += snprintf(c + n, 500, "M %d 0 %d %d %s\n", i * (W / k), W / k, PG_H, p); }
    write(li_in, c, n);
}
static int li_scan(const char *dir)             // le pagine di una cartella .pagine: quante
{
    struct dirent de, *r; DIR *d = opendir(dir); int i, n = 0;
    if (!d) return 0;
    while (n < PDF_MAX && !readdir_r(d, &de, &r) && r) {
        if (!is_img(de.d_name) || strlen(de.d_name) >= sizeof pdf_n[0]) continue;
        for (i = n++; i > 0 && strcmp(pdf_n[i-1], de.d_name) > 0; i--) memcpy(pdf_n[i], pdf_n[i-1], sizeof pdf_n[0]);
        strcpy(pdf_n[i], de.d_name);
    }
    closedir(d); return n;
}
static int pf_event(char *s, int v);
static void li_tick(void)
{
    static char b[1024]; static int n; int r, v[5], i; char *s, *e; const char *q;
    if (li_ev < 0) { n = 0; return; }
    if ((r = read(li_ev, b + n, sizeof b - 1 - n)) <= 0) return;
    n += r; b[n] = 0;
    for (s = b; (e = strchr(s, '\n')); s = e + 1) {
        *e = 0; for (i = 0, q = s + 2; i < 5; i++) { v[i] = atoi(q); q = skip(q, 1); }
        if (!LI_ON) continue;
        if (s[0] == 'W') { li_pw = v[0]; inval_all(); continue; }
        if (s[0] == 'H') { zm_big(v[0], v[1], v[2]); continue; }
        if (li_pdf == 2 && pf_event(s, v[0])) { if (li_ev < 0) { n = 0; return; } continue; }
        if (v[0]) continue;
        if (s[0] == 'F') memcpy(li_fr[BK_COLS > 1 && v[1] >= W / 2], v + 1, sizeof li_fr[0]);
        if (s[0] == 'D') inval(v[1], TOPH + v[2], v[3], v[4]);
        if (s[0] == 'E') say("Una pagina non si può leggere");
    }
    n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
}
static int li_zoom(int x)                       // la pagina sotto le dita
{
    char p[600]; int i = BK_COLS > 1 && x >= W / 2;
    if (!LI_ON || !bk_img || !li_px || li_pw != W || ix_on) return 0;
    if (zm.z > 256) return 1;
    if (bk_page + i >= bk_np) i = 0;
    if (li_fr[i][2] < 1) return 0;
    li_ppath(p, sizeof p, bk_page + i); zm_begin(li_px, W, li_fr[i][0], li_fr[i][1], li_fr[i][2], li_fr[i][3], p, RUNDIR "/libro.fb.z", li_in); return 1;
}


// ---------------------------------------------------------- i file PDF. Li disegna PDFBIN, che parla come FOTOBIN; qui l'apertura, l'indice, il testo da leggere come un libro ("Testo") e i collegamenti
#define PF_IDX LI_DIR "/libro.idx"
#define PF_TXT LI_DIR "/libro.txt"
static int pf_wait, pf_perc, pf_dir, pf_da = -1, pf_a; static char pf_for[200];         // pf_for: il PDF di cui PF_TXT e' il testo; pf_dir: dove si girava, se sotto il dito non c'e' un collegamento; pf_da, pf_a: le pagine da cui e a cui ha portato l'ultimo collegamento
static void pf_cmd(const char *s) { if (li_prog()) write(li_in, s, strlen(s)); }
static void pf_open(const char *path, int page)      // page: -1 dove si era arrivati
{
    char c[300]; int t;
    if (!exists(PDFBIN)) { say("I PDF li prepara il PC con archivio.py, poi sono in Libri"); return; }
    if (path[0] != '/' || strlen(path) >= sizeof li_path) { say("Non si può aprire"); return; }
    bk_take(S_BOOKS); li_close(); if (path != li_path) strlcpy(li_path, path, sizeof li_path);
    li_pdf = 2; li_txt = pf_wait = 0; pf_da = -1; bk_txt[bk_len = 0] = 0;
    bk_show(S_BOOKS, "PDF", li_path); bk_img = 1; bk_page = page >= 0 ? page : li_get(li_path, &t);
    snprintf(c, sizeof c, "P %s\n", li_path); pf_cmd(c); inval_all();
}
static void pf_index(void)                      // le voci dell'indice diventano capitoli: una riga di bk_txt e la sua pagina
{
    static char b[200000]; char *l, *e, *g, *t; int n = 0;
    ix_n = 0; rdfile(PF_IDX, b, sizeof b);
    for (l = b; *l && ix_n < IX_MAX; l = e) {       // livello TAB pagina TAB titolo
        if ((e = strchr(l, '\n'))) *e++ = 0; else break;
        if (!(g = strchr(l, '\t')) || !(t = strchr(g + 1, '\t')) || n + strlen(t) + 4 > BK_TXT) continue;
        ix_pg[ix_n] = atoi(g + 1); ix_at[ix_n++] = n; n += snprintf(bk_txt + n, 400, "%s%s\n", *l == '0' ? "# " : "## ", t + 1);
    }
    bk_txt[n] = 0; bk_len = n; inval(0, NAVY, W, NAVH); if (ix_on) { ix_scroll(); inval_all(); }
}
static void pf_text(void)                       // il testo, da leggere come un libro; la prima volta lo prepara PDFBIN
{
    int fd, r, h, i, pg = bk_page; char t[60], b[24]; static char o[120000]; const char *q;
    if (!bk_np || pf_wait) return;
    if (strcmp(pf_for, li_path) || !exists(PF_TXT)) { pf_wait = 1; pf_perc = 0; unlink(PF_TXT); pf_for[0] = 0; pf_cmd("T " PF_TXT "\n"); inval(0, 0, W, TOPH); inval_btn(B_PFTXT); return; }
    if ((fd = open(PF_TXT, O_RDONLY | O_CLOEXEC)) < 0) return;
    bk_take(S_BOOKS); stem(t, sizeof t, li_path); h = snprintf(bk_txt, 100, "# %s\n", t);
    for (bk_len = h; bk_len < BK_TXT && (r = read(fd, bk_txt + bk_len, BK_TXT - bk_len)) > 0;) bk_len += r;
    close(fd); memset(bk_txt + bk_len, 0, 8);
    rdfile(PF_TXT ".p", o, sizeof o); for (q = o, i = 0; i < pg && *q; i++) { q = strchr(q, '\n'); if (!q) { q = o; break; } q++; }
    strlcpy(b, q, sizeof b); li_txt = 1; bk_show(S_BOOKS, "Testo del PDF", li_path); if (pg) bk_pos = imin(h + atoi(b), imax(0, bk_len - 1)); inval_all();
}
static void pf_pages(void)                      // dal testo alle pagine, dove si stava leggendo
{
    static char o[120000]; const char *q; int i = 0, h; const char *e = strchr(bk_txt, '\n');
    h = e ? e - bk_txt + 1 : 0; rdfile(PF_TXT ".p", o, sizeof o);
    for (q = o; *q && atoi(q) + h <= bk_pos + 2; i++) { if (!(q = strchr(q, '\n'))) break; q++; }
    pf_open(li_path, imax(0, i - 1));
}
static int pf_tap(int x, int y)                 // forse c'e' un collegamento: lo sa PDFBIN (risposta L)
{
    char c[48]; int i = BK_COLS > 1 && x >= W / 2, *f = li_fr[i];
    if (!bk_np || li_pw != W || pf_wait || f[2] < 1 || bk_page + i >= bk_np || x < f[0] || x >= f[0] + f[2] || y - TOPH < f[1] || y - TOPH >= f[1] + f[3]) return 0;
    pf_dir = x < W * 3 / 10 ? -1 : 1; snprintf(c, sizeof c, "L %d %d %d\n", bk_page + i, (x - f[0]) * 1000 / f[2], (y - TOPH - f[1]) * 1000 / f[3]); pf_cmd(c); return 1;
}
static int pf_undo(void)                         // "Indietro" subito dopo un collegamento: la pagina di prima
{
    int ok = li_pdf == 2 && bk_img && pf_da >= 0 && bk_page == pf_a;
    if (ok) { bk_page = pf_da; li_show(); inval_all(); }
    pf_da = -1; return ok;
}
static int pf_event(char *s, int v)
{
    static char u[720];
    switch (s[0]) {
    case 'P':
        if (v < 1) { li_close(); go_ret(); say(v < 0 ? "Questo PDF è protetto da una password" : "Questo PDF non si può aprire"); return 1; }
        bk_np = v; bk_page = imax(0, imin(bk_page, v - 1)); li_show(); pf_cmd("I " PF_IDX "\n"); inval_all(); return 1;
    case 'I': if (bk_img) pf_index(); return 1;
    case 'T':
        if (s[2] != '-') { if (pf_wait && v != pf_perc) { pf_perc = v; inval(0, 0, W, TOPH); } return 1; }
        if (!pf_wait) return 1;
        pf_wait = 0; inval(0, 0, W, TOPH); inval_btn(B_PFTXT);
        if (v > -20) { say("Qui il testo non c'è: le pagine sono immagini"); return 1; }
        strlcpy(pf_for, li_path, sizeof pf_for); if (!ix_on && !dlg_on) pf_text(); return 1;
    case 'L':
        if (v == -2) { bk_step(pf_dir); return 1; }
        if (v >= 0) { if (v < bk_np) { pf_da = bk_page; bk_page = v; li_show(); pf_a = bk_page; if (pf_a == pf_da) pf_da = -1; inval_all(); } return 1; }
        strlcpy(u, skip(s, 2), sizeof u);
        if (!strncmp(u, "mailto:", 7)) { char *e = strchr(u, '?'); if (e) *e = 0; if (po_ready()) cp_new(0, u + 7); else say(clip(&f_txt, u + 7, 600)); }
        else if (!strncmp(u, "http", 4)) w_visit(u); else say("Collegamento non riconosciuto");
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------- EPUB
// motore.c ne fa un testo come quelli che prepara archivio.py; poi e' un libro come gli altri. Circa un secondo.
#define EB_OUT LI_DIR "/libro.epub.txt"
static int eb_pid, eb_scr; static char eb_path[200];
static void eb_open(const char *path)
{
    static char a[200]; static char *av[] = {(char *)NSDIR "/nsfb", (char *)"--app", (char *)"libri", (char *)"-", (char *)"epub", a, (char *)EB_OUT, 0}, *ev[] = {(char *)"PATH=/bin", (char *)"GABBIA=lettura", 0}; int i, o;
    if (strlen(path) >= sizeof eb_path) { say("Non si può aprire"); return; }
    if (eb_pid) { KILL(eb_pid, SIGTERM); eb_pid = 0; }
    strcpy(a, path); gb_cart(LI_DIR, GB_LETT, 0); unlink(EB_OUT);
    if (exists(av[0]) && (eb_pid = spawn(av, ev, RUNDIR "/epub.log", &i, &o))) { close(i); close(o); } else { eb_pid = 0; say("Il lettore di EPUB non è disponibile"); return; }
    strcpy(eb_path, a); eb_scr = scr; say("Preparo il libro...");
}
static void eb_name(void)                       // quelli scaricati hanno nomi illeggibili: prendono titolo e autore da dentro
{
    char t[100], s[100], a[60], p[300]; const char *e = strchr(bk_txt, '\n'), *f; int n;
    if (strncmp(bk_txt, "# ", 2) || !e || strcmp(base(eb_path), dl_name)) return;
    n = imin(e - bk_txt - 2, 56); while (n && (bk_txt[2+n] & 0xC0) == 0x80) n--;
    memcpy(s, bk_txt + 2, n); s[n] = 0; lb_part(t, s, 56); a[0] = 0;
    if ((f = strchr(e + 1, '\n')) && e[1] != '#' && f - e < 30) { memcpy(s, e + 1, f - e - 1); s[f - e - 1] = 0; lb_part(a, s, 30); }
    if (!t[0]) return;
    snprintf(s, sizeof s, a[0] ? "%s - %s.epub" : "%s.epub", t, a); snprintf(p, sizeof p, DL_DIR "/%s", s);
    if (my_syscall2(__NR_rename, eb_path, p) < 0) return;
    strcpy(dl_name, s); strlcpy(eb_path, p, sizeof eb_path);
}
static void eb_done(void)
{
    static char w[96]; int fd, r, t; char *e;
    eb_pid = 0; if (scr != eb_scr || dlg_on) { unlink(EB_OUT); return; }          // intanto si e' andati altrove
    r = rdfile(EB_OUT, w, sizeof w);
    if (r < 4 || strncmp(w, "OK\n", 3) || (fd = open(EB_OUT, O_RDONLY | O_CLOEXEC)) < 0) {
        unlink(EB_OUT); if ((e = strchr(w, '\n'))) *e = 0;
        say(!strncmp(w, "ERR ", 4) ? w + 4 : "Questo libro non si può leggere"); return;
    }
    bk_take(S_BOOKS); li_close(); read(fd, w, 3);
    for (bk_len = 0; bk_len < BK_TXT && (r = read(fd, bk_txt + bk_len, BK_TXT - bk_len)) > 0;) bk_len += r;
    close(fd); unlink(EB_OUT); memset(bk_txt + bk_len, 0, 8);
    if (in_dir(eb_path, DL_DIR)) eb_name();
    strcpy(li_path, eb_path); li_pdf = 3; li_txt = 0; bk_show(S_BOOKS, "EPUB", li_path); r = li_get(li_path, &t); bk_pos = r >= 0 && r < bk_len ? r : 0;
}

// ---------------------------------------------------------- aprire un libro
static int li_type(const char *p) { return ends(p, ".pagine") ? 1 : is_ext(p, ".pdf") ? 2 : is_ext(p, ".epub") ? 3 : 0; }
static void li_load(const char *path, int page)
{
    char p[200]; int pos, total, fd, r, k = li_type(path);
    strlcpy(p, path, sizeof p);
    if (k == 2) { pf_open(p, page); return; }
    if (k == 3) { eb_open(p); return; }
    pos = li_get(p, &total);
    if (k) {
        r = li_scan(p); if (!r) { say("Il libro è vuoto"); return; }
        bk_take(S_BOOKS); li_close(); bk_txt[bk_len = 0] = 0; strcpy(li_path, p); li_pdf = 1; li_txt = 0;
        bk_show(S_BOOKS, "PDF", li_path); bk_img = 1; bk_np = r; bk_page = page >= 0 ? page : pos; if (bk_page < 0 || bk_page >= r) bk_page = 0;
        li_show(); return;
    }
    if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) { say("Non si può leggere"); return; }
    bk_take(S_BOOKS); for (bk_len = 0; bk_len < BK_TXT && (r = read(fd, bk_txt + bk_len, BK_TXT - bk_len)) > 0;) bk_len += r;
    close(fd); memset(bk_txt + bk_len, 0, 8);
    strcpy(li_path, p); li_pdf = li_txt = 0; bk_show(S_BOOKS, "Libro", li_path); bk_pos = pos >= 0 && pos < bk_len ? pos : 0;
}
static void li_open(int i) { if (i >= 0 && i < li_n) li_load(LI[i].path, -1); }
static int li_file(const char *path, int from) { int k = li_type(path); if (k == 2) pf_open(path, -1); else if (k == 3) eb_open(path); else return 0; return 1; }
static int li_reopen(int s)                     // dalle app recenti, o tornando da un'altra app
{
    if (s == S_LIB) { go(s); return 1; }
    if (s != S_READ) return 0;
    if (bk_from == S_BOOKS && !bk_free) {       // la pagina c'e' ancora
        strlcpy(li_path, bk_url, sizeof li_path); li_pdf = li_type(li_path); li_txt = li_pdf == 2 && !bk_img;
        if (!bk_img) { bk_again(); return 1; }
        if (exists(li_path)) { li_load(li_path, bk_page); return 1; }
    }
    if (!li_path[0] || !exists(li_path)) return 0;
    li_load(li_path, -1); return 1;
}

// ---------------------------------------------------------- togliere un libro scaricato
static int li_any(void) { int i; for (i = 0; i < li_n; i++) if (li_mine(LI[i].path)) return 1; return 0; }
static char li_rm[200];
static void li_tap(int i)
{
    if (i < 0 || i >= li_n) return;
    if (!li_del) { li_open(i); return; }
    if (!li_mine(LI[i].path)) { say(LI[i].pdf || strcmp(LI[i].path, LI_GUIDE) ? "Questo si toglie dal PC, con archivio.py" : "La guida non si può togliere"); return; }
    strcpy(li_rm, LI[i].path); ask(B_BKDEL, LI[i].pdf && LI[i].pdf < 3 ? "Eliminare questo PDF?" : "Eliminare questo libro?", LI[i].pdf ? "Il file sparisce dall'iPad." : "Si può scaricare di nuovo dalla Biblioteca.", "Elimina", 1); stem(dlg.l2, 56, li_rm);
}
static int li_confirm(int act)
{
    if (act != B_BKDEL) return 0;
    if (unlink(li_rm)) say("Non si può eliminare"); else { li_put(li_rm, 0, 0); say("Libro eliminato"); }
    li_del = 0; li_list(); inval_all(); return 1;
}


// ---------------------------------------------------------- Biblioteca
#define LB_OUT RUNDIR "/catalogo.dat"
#define LB_TMP RUNDIR "/libro.dat"
static int lb_pid, lb_sel = -1; static char lb_file[200];      // il libro che si sta scaricando
static void lb_path(char *o, int n, int i)      // "Titolo - Autore.txt"
{
    char t[92], u[44]; lb_part(t, SR.it[i].title, 90); lb_part(u, SR.it[i].desc, 40);
    snprintf(o, n, LB_DIR "/%s%s%s.txt", t, u[0] ? " - " : "", u);
}
static const char *sr_say(int w)
{
    static const char *const t[] = {"Cerca un titolo o un autore: tocca qui", "Scrivi un titolo o un autore e premi Invio", "Leggo il catalogo...", "Nessun libro trovato", "Biblioteca", "Libri gratuiti di Project Gutenberg."};
    return t[w];
}
static void sr_ask(const char *q) { if (!lb_pid) lb_sel = -1; sr_run(1, "lc", q, LB_OUT); }           // senza parole: i piu' letti
static int sr_hot(int i) { return lb_pid && lb_sel == i; }
static int sr_wait(void) { return sr_job == 1; }
static const char *sr_tag(int i, unsigned *c)
{
    char p[200];
    lb_path(p, sizeof p, i); if (exists(p)) return "Nella libreria";
    if (!sr_hot(i)) return 0;
    return "Scarico...";
}
static int lb_copy(void)                        // da LB_TMP, saltando la prima riga, a lb_file
{
    char t[210]; int a, b, r = 0, w = 0; long n = 0; struct stat st;
    if (stat(LB_TMP, &st) || (a = open(LB_TMP, O_RDONLY | O_CLOEXEC)) < 0) { strlcpy(nw_err, "Il libro non si può salvare", sizeof nw_err); return 0; }
    if (lb_used() + st.st_size > LB_TOT) { close(a); strlcpy(nw_err, "La libreria è piena: elimina qualche libro", sizeof nw_err); return 0; }
    mkdir(DOCDIR, 0755); mkdir(LB_DIR, 0755); snprintf(t, sizeof t, "%s~", lb_file); read(a, io, 3);
    if ((b = open(t, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) >= 0) { while ((r = read(a, io, sizeof io)) > 0 && (w = write(b, io, r)) == r) n += r; close(b); }
    close(a); if (b >= 0 && !r && n && my_syscall2(__NR_rename, t, lb_file) >= 0) return 1;
    unlink(t); strlcpy(nw_err, "Il libro non si può salvare", sizeof nw_err); return 0;
}
static void lb_done(void)
{
    char head[128]; int ok;
    lb_pid = 0; lb_sel = -1; ok = nw_read(LB_TMP, head, sizeof head) && lb_copy(); unlink(LB_TMP);
    if (!ok) { say(nw_err); inval_all(); } else if (scr == S_LIB) li_load(lb_file, -1); else say("Libro scaricato: lo trovi in Libri");
}
static void lb_tap(int i)
{
    char p[200];
    if (i < 0 || i >= SR.n) return;
    if (SR.edit) { SR.edit = 0; shift = 0; }
    lb_path(p, sizeof p, i); if (exists(p)) { li_load(p, -1); return; }
    if (lb_pid) { say("Sto già scaricando un libro"); return; }
    if (lb_used() > LB_TOT - (1 << 20)) { say("La libreria è piena: elimina qualche libro"); return; }
    strcpy(lb_file, p); lb_pid = nw_start("libri", "lb", SR.it[i].key, LB_TMP); lb_sel = lb_pid ? i : -1;
    say(lb_pid ? "Scarico il libro..." : nw_err); inval_all();
}
static void lb_open(void) { go(S_LIB); sc_sr.pos = 0; if (!SR.n && sr_job != 1) { SR.in[SR.il = 0] = 0; sr_search(); inval_all(); } }

// ---------------------------------------------------------- schermate
static void li_layout(void)
{
    int i;
    if (scr == S_LIB) { sr_layout(); nav(B_LBTOP, 450, 200, SR.q[0] ? ST_TXT : ST_NORM, SY_star " I più letti"); return; }
    if (scr == S_BOOKS) {
        sc_li.x = 12; sc_li.y = BL_Y; sc_li.w = W - 24; sc_li.h = BL_H; sc_li.max = imax(0, li_n * BL_ROW - BL_H); sc_li.pos = imin(sc_li.pos, sc_li.max);
        for (i = 0; i < li_n; i++) { int a = BL_Y + i * BL_ROW - sc_li.pos, b = imin(a + BL_ROW, BL_Y + BL_H); a = imax(a, BL_Y); if (b > a) add(B_ROW + i, 18, a, W - 40, b - a, ST_ROW, 0); }
        nav(B_LIB, 292, 200, ST_ACC, SY_library_books " Biblioteca"); if (li_any()) nav(B_BKDEL, 500, 150, li_del ? ST_NORM : ST_TXT, li_del ? SY_check " Fine" : SY_delete " Elimina...");
        return;
    }
    if (li_txt) { bk_nav(B_PFPAG, SY_picture_as_pdf " Pagine"); return; }
    bk_turns();
    if (!bk_img) { nav(B_BFM, 564, 62, bk_size ? ST_TXT : ST_DIS, SY_text_decrease); nav(B_BFP, 632, 62, bk_size < 2 ? ST_TXT : ST_DIS, SY_text_increase); }
    if (li_pdf == 2) nav(B_PFTXT, 564, 130, bk_np ? pf_wait ? ST_NORM : ST_TXT : ST_DIS, SY_text_fields " Testo");
    nav(B_BTHEME, 700, 150, bk_img && bk_inv ? ST_NORM : ST_TXT, bk_img ? SY_contrast " Notte" : SY_contrast " Tema"); nav(B_IXOPEN, 856, 160, ST_NORM, bk_img && !ix_n ? "Vai a pagina" : SY_toc " Indice");
}
static void li_draw_list(void)
{
    int i, y, sy0 = cy0, sy1 = cy1; char b[64];
    card(12, TOPH + 8, W - 24, NAVY - TOPH - 16); text(&f_title, 34, TOPH + 20, "La tua libreria", C(ON_SURFACE));
    snprintf(b, sizeof b, li_n == 1 ? "1 libro" : "%d libri", li_n); textr(&f_small, W - 40, TOPH + 24, b, C(ON_SURFACE_VAR));
    if (!li_n || (li_n == 1 && !strcmp(LI[0].path, LI_GUIDE))) empty(TOPH + PG_H / 2 - 110, SY_library_books, "Tocca Biblioteca per scaricare libri gratuiti", "I tuoi (epub, pdf, txt) arrivano da Internet, dalla Posta o dal PC con archivio.py.");
    cy0 = imax(cy0, BL_Y); cy1 = imin(cy1, BL_Y + BL_H);
    for (i = 0; i < li_n; i++) {
        char t[160]; const char *au, *s; unsigned h = 0; const unsigned *q;
        y = BL_Y + i * BL_ROW - sc_li.pos;
        if (y >= cy1 || y + BL_ROW <= cy0) continue;
        veil(B_ROW + i, 18, y + 2, W - 40, BL_ROW - 4, 12); if (i + 1 < li_n) line(92, y + BL_ROW - 1, W - 132);
        stem(t, sizeof t, LI[i].path); for (s = t; *s; s++) h = h * 31 + (unsigned char)*s;
        au = li_mine(LI[i].path) && !LI[i].pdf ? li_author(t) : 0; q = as_icon[h % AS_HUES][as_dk];
        rrect(34, y + 8, 40, 56, 6, q[0], 256); fill(41, y + 8, 2, 56, q[1]); rrect(49, y + 19, 18, 3, 1, q[1], 256); rrect(49, y + 27, 12, 3, 1, q[1], 256);        // la copertina
        text(&f_txt, 92, y + 13, clip(&f_txt, t, W - 250), C(ON_SURFACE));
        text(&f_small, 92, y + 40, au ? clip(&f_small, au, W - 250) : LI[i].pdf == 3 ? "EPUB" : LI[i].pdf ? "PDF" : "Testo", C(ON_SURFACE_VAR));
        if (li_del && li_mine(LI[i].path)) { rrect(W - 150, y + 14, 110, 44, 22, C(ERROR_BOX), 256); textc(&f_lab, W - 150, y + 14, 110, 44, "Elimina", C(ON_ERROR_BOX)); }
        else if (LI[i].perc >= 0) { snprintf(b, sizeof b, "%d%%", imin(100, LI[i].perc)); textr(&f_lab, W - 40, y + (BL_ROW - f_lab.h) / 2, b, C(ACCENT)); }
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_li);
}
static void li_draw(void)
{
    int x, y;
    if (scr == S_LIB) { sr_draw(); return; }
    if (scr == S_BOOKS) { li_draw_list(); return; }
    if (!bk_img) return;                        // il testo lo disegna il lettore
    if (zm.z > 256 && li_px && li_pw == W) { zm_draw(bk_inv ? 0 : C(SURFACE_DIM), bk_inv ? 0xffffff : 0); return; }
    fill(0, TOPH, W, PG_H, bk_inv ? 0 : C(SURFACE_DIM));       // attorno alla pagina, che e' sempre com'e' (o invertita con Notte)
    if (li_px && li_pw == W) for (y = imax(cy0, TOPH); y < imin(cy1, NAVY); y++) {
        const unsigned *s = li_px + (y - TOPH) * W; unsigned *d = bb + y * W, inv = bk_inv ? 0xffffff : 0;
        for (x = cx0; x < cx1; x++) if (s[x]) d[x] = (s[x] & 0xffffff) ^ inv;
    }
    if (!bk_np) textc(&f_big, 0, H / 2 - 40, W, 40, "Apro il PDF...", bk_inv ? RGB(255,255,255) : C(ON_SURFACE));
}
static const char *li_title(char *b, int n)      // titolo della barra in alto
{
    int l;
    if (scr == S_BOOKS) return "Libri";
    if (scr == S_LIB) return "Biblioteca";
    stem(b, imin(n, 60), li_path); if (li_mine(li_path) && !li_pdf) { char t[160]; stem(t, sizeof t, li_path); li_author(t); strlcpy(b, t, imin(n, 60)); }
    l = strlen(b);
    if (li_pdf == 2 && pf_wait) snprintf(b + l, n - l, "  (preparo il testo: %d%%)", pf_perc);
    else if (bk_img && bk_np) { if (BK_COLS > 1 && bk_page + 1 < bk_np) snprintf(b + l, n - l, "  (%d-%d di %d)", bk_page + 1, bk_page + 2, bk_np); else snprintf(b + l, n - l, "  (%d di %d)", bk_page + 1, bk_np); }
    return b;
}
static int li_back(void)
{
    if (scr == S_READ) { if (li_txt) { pf_pages(); return 1; } return pf_undo(); }
    if (scr == S_LIB) { if (sr_back()) return 1; if (rt_here()) return 0; go(S_BOOKS); return 1; }
    if (!li_del) return 0;
    li_del = 0; inval_all(); return 1;
}
static int li_action(int id)
{
    if (scr == S_BOOKS && id >= B_ROW) { li_tap(id - B_ROW); return 1; }
    if (scr == S_LIB && id >= B_ROW) { lb_tap(id - B_ROW); return 1; }
    if (scr == S_LIB && sr_action(id)) return 1;
    switch (id) {
    case B_LIBRI: go(S_BOOKS); break;
    case B_LIB: lb_open(); break;
    case B_LBTOP: SR.edit = 0; SR.in[SR.il = 0] = 0; sr_search(); inval_all(); break;
    case B_BKDEL: li_del = !li_del; if (li_del) say("Tocca il libro da eliminare"); inval_all(); break;
    case B_PFTXT: pf_text(); break;
    case B_PFPAG: pf_pages(); break;
    default: return 0;
    }
    return 1;
}

// ---------------------------------------------------------- aggancio al sistema
static void li_enter(int from) { li_del = 0; if (scr == S_BOOKS) li_list(); }
static void li_leave(int to) { if (scr == S_READ) { li_save(); li_close(); } if (scr == S_LIB) SR.edit = 0; li_del = 0; }
static void li_stop(void) { li_save(); li_close(); sr_stop(); if (eb_pid) KILL(eb_pid, SIGTERM); if (lb_pid) KILL(lb_pid, SIGTERM); eb_pid = lb_pid = 0; }
static void li_reaped(int pid)
{
    if (!pid) return;
    if (pid == li_pid) { li_pid = 0; li_close(); if (LI_ON) say("Il lettore delle pagine si è interrotto"); }
    else if (pid == eb_pid) eb_done(); else if (pid == lb_pid) lb_done(); else if (pid == sr_pid) { sr_pid = sr_job = 0; sr_got(LB_OUT); }
}
static int li_touch(int ev, int x, int y) { return ev == T_TAP && li_pdf == 2 && bk_img && pf_tap(x, y); }
static int li_kb(void) { return scr == S_LIB && SR.edit; }
static const char *li_typing(void) { return SR.in; }
static struct scroll *li_scroller(void) { return scr == S_BOOKS ? &sc_li : scr == S_LIB ? &sc_sr : 0; }
static void li_find(int load)
{
    char t[260]; int i, k; const char *s;
    if (load) { li_list(); return; }
    for (i = k = 0; i < li_n && k < 6; i++) { stem(t, sizeof t, LI[i].path); if (fd_all(t)) { s = li_author(t); fd_add("Libro", i, t, s ? s : ""); k++; } }
}
static int li_found(int i) { if (i < 0) return 0; li_open(i); return 1; }
static const struct ap_word li_words[] = {{B_LIBRI, "Libri", "leggere romanzi pdf epub guida istruzioni"}, {B_LIB, "Biblioteca", "gutenberg scaricare romanzi libri"}, {0}};
APP = {APP_HEAD("libri", "Libri"), .home = B_LIBRI, .ord = 70, .scr = {S_BOOKS, S_LIB}, .words = li_words, .find_ord = 50, .ev = {&li_ev}, .sym = &ic_book_2, .hue = 13, .stop = li_stop, .reopen = li_reopen, .save = li_save,
    .leave = li_leave, .enter = li_enter, .layout = li_layout, .draw = li_draw, .title = li_title, .action = li_action, .confirm = li_confirm, .back = li_back, .kb = li_kb, .key = sr_key, .typing = li_typing,
    .scroller = li_scroller, .touch = li_touch, .zoom = li_zoom, .tick = li_tick, .reaped = li_reaped, .open = li_file, .find = li_find, .found = li_found, .page = li_show};
