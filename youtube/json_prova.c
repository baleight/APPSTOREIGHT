/* json_prova.c - controlla json.h: valori, testi con accenti e simboli, risposte tagliate a meta' o rovinate a caso. json_prova [FILE.json...] */
#include <stdio.h>
#include "json.h"
static int err;
#define OK(c, n) do { if (!(c)) { printf("ERR %s\n", n); err++; } } while (0)
static int conta(struct js *v, void *d) { (void)v; ++*(int *)d; return 0; }
static char *copia(const char *s, int n) { char *p = malloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }     /* giusta di misura: chi legge oltre si fa vedere */
int main(int argc, char **argv)
{
    static const char T[] = "{\"a\": {\"b\": [1, \"due\", {\"c\": \"perch\\u00e9 \\ud83d\\ude00 \\\"si\\\"\\n\"}], \"n\": \"12345\", \"vuoto\": {}, \"v\": []}, \"x\": true, \"y\": null, \"a2\": -5, \"b\": [{\"r\": 1}, {\"r\": {\"r\": 2}}]}";
    struct js_mem m; char *t = copia(T, sizeof T - 1); struct js *r = js_leggi(&m, t); int i, n = 0;
    OK(r != 0, "si legge"); OK(!strcmp(js_testo(js_in(r, "a.b.2.c"), ""), "perch\xc3\xa9 \xf0\x9f\x98\x80 \"si\"\n"), "testo con accenti e faccine"); OK(js_num(js_in(r, "a.n"), 0) == 12345, "numero fra virgolette");
    OK(js_num(js_in(r, "a2"), 0) == -5, "numero"); OK(js_in(r, "a.b")->n == 3 && js_in(r, "a.vuoto")->n == 0, "quante voci"); OK(!js_in(r, "a.b.7.c") && !js_in(r, "x.y") && !strcmp(js_testo(js_in(r, "zz"), "no"), "no"), "quello che manca");
    js_ogni(r, "r", conta, &n); OK(n == 3, "ogni voce con quel nome, anche una dentro l'altra"); OK(js_primo(r, "c") == js_in(r, "a.b.2.c"), "la prima"); js_libera(&m); free(t);
    for (i = 0; i < (int)sizeof T - 1; i++) { t = copia(T, i); if (js_leggi(&m, t)) { printf("ERR tagliato a %d\n", i); err++; js_libera(&m); } free(t); }
    { unsigned c = 7; for (i = 0; i < 200000; i++) { int k; t = copia(T, sizeof T - 1); for (k = 0; k < 3; k++) { c = c * 1664525 + 1013904223; t[(c >> 8) % (sizeof T - 1)] = "\"\\{}[],:u0a "[c >> 28 & 11]; } if (js_leggi(&m, t)) { js_primo(m.p->v, "zz"); js_libera(&m); } free(t); } }
    { t = malloc(5001); memset(t, '[', 5000); t[5000] = 0; OK(!js_leggi(&m, t), "cinquemila parentesi"); free(t); }
    for (i = 1; i < argc; i++) { FILE *f = fopen(argv[i], "rb"); long l; if (!f) continue; fseek(f, 0, SEEK_END); l = ftell(f); rewind(f); t = malloc(l + 1); l = fread(t, 1, l, f); t[l] = 0; fclose(f); r = js_leggi(&m, t); n = 0; if (r) { js_ogni(r, "videoId", conta, &n); js_libera(&m); } printf("%s: %s, %ld byte, %d videoId\n", argv[i], r ? "letto" : "NON letto", l, n); free(t); }
    printf("ERRORI: %d\n", err); return err != 0;
}
