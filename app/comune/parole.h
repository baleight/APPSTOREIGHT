// parole.h - cercare fra i nomi, senza guardare maiuscole e accenti: Contatti e Posta.
static int co_word(const char *p, const char *w)        // w comincia una parola di p? Senza maiuscole ne' accenti
{
    const char *a, *b;
    while (*p) {
        for (a = p, b = w; *b;) if (!*a || ix_fold(utf8(&a)) != ix_fold(utf8(&b))) { b = 0; break; }
        if (b) return 1;
        while (*p && *p != ' ' && *p != '.' && *p != '@' && *p != '-' && *p != '\'') p++;
        if (*p) p++;
    }
    return 0;
}
static const char *co_next(const char *q, char *w)      // la prossima parola cercata; 0 = finite
{ int l = 0; while (*q == ' ') q++; if (!*q) return 0; while (*q && *q != ' ') { if (l < 46) w[l++] = *q; q++; } w[l] = 0; return q; }
static int co_all(const char *a, const char *b, const char *q) { char w[48]; while ((q = co_next(q, w))) if (!co_word(a, w) && !co_word(b, w)) return 0; return 1; }
