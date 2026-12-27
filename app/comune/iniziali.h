// iniziali.h - il cerchio con le iniziali di una persona: la tinta dipende dal nome, quindi e' sempre la stessa.
static int in_cap(const char **p) { int c = utf8(p); return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c < 0xFF) ? c - 32 : c; }
static void co_face(int x, int y, int r, const char *name)
{
    unsigned h = 0; const char *p = name, *e = strrchr(name, ' '); char t[12]; int n = 0;
    while (*p) h = h * 31 + (unsigned char)*p++;
    for (p = name; *p == ' ' || *p == '"' || *p == '(' || *p == '\''; p++) ;
    if (*p) n += u8put(t + n, in_cap(&p));
    if (e && e[1] && e > name) { e++; n += u8put(t + n, in_cap(&e)); }
    t[n] = 0; disk(x + r, y + r, r, as_icon[h % AS_HUES][as_dk][0]); textc(r > 25 ? &f_big : &f_lab, x, y, 2 * r, 2 * r, t, as_icon[h % AS_HUES][as_dk][1]);
}
