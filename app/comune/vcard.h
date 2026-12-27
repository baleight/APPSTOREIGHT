// vcard.h - le righe dei file .vcf e .ics ("NOME;PARAMETRI:valore"): le leggono Contatti e Agenda.
static int co_is(const char *h, const char *k) { int n = strlen(k); return !strncmp(h, k, n) && (h[n] == ';' || h[n] == ':' || !h[n]); }
static char *co_line(char **s, char **v)        // la prossima proprieta' di un file .vcf, rimessa su una riga sola: testa e valore; 0 alla fine
{
    char *p = *s, *o, *h; int qp = 0, q = 0, i;
    while (*p == '\r' || *p == '\n') p++;
    if (!*p) return 0;
    h = o = p; *v = 0;
    while (*p) {
        if (*p == '\r' && p[1] == '\n') { p++; continue; }
        if (*p == '\n') {
            if (p[1] == ' ' || p[1] == '\t') { p += 2; continue; }                 // riga piegata
            if (qp && o > h && o[-1] == '=') { o--; p++; continue; }
            p++; break;
        }
        if (*p == '"' && !*v) q = !q;
        if (*p == ':' && !*v && !q) {
            *o++ = 0; *v = o; p++; for (i = 0; h[i]; i++) if (h[i] >= 'a' && h[i] <= 'z') h[i] -= 32;
            qp = strstr(h, "QUOTED-PRINTABLE") != 0; continue;
        }
        *o++ = *p++;
    }
    *s = p; if (o < p || !*p) *o = 0;
    if (!*v) *v = o;
    for (o = h; *o && *o != ';' && *o != '.'; o++) ;
    return *o == '.' ? o + 1 : h;               // senza "item1."
}
static int co_unesc(char *o, int n, const char *v, int comp)    // il valore in chiaro; comp >= 0: solo quella parte fra i punti e virgola
{
    int l = 0, k = 0;
    for (; *v && *v != '\n'; v++) {
        int c = *v;
        if (c == ';' && comp >= 0) { if (k++ == comp) break; continue; }
        if (c == '\\' && v[1] && v[1] != '\n') { c = *++v; if (c == 'n' || c == 'N') c = '\n'; }
        if ((comp < 0 || k == comp) && l < n - 1) o[l++] = c;
    }
    while (l && (o[l-1] & 0xC0) == 0x80 && *v && *v != '\n' && *v != ';') l--;
    o[l] = 0; return l;
}
