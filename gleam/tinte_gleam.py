#!/usr/bin/env python3
"""tinte_gleam.py - i colori di GleamOS nei ruoli del sistema (desktop/tinte.py), per l'app Tema Gleam.

  tinte_gleam.py CARTELLA_DESKTOP > ../app/gleam/gleam_dati.h      controlla anche i contrasti: esce con 1 se uno non va

I sette accenti e i fondi sono quelli di GleamOS (src/gleam-glass-ui.c, licenza MIT). Dove il bianco sopra l'accento non si leggerebbe (meno di 4,5:1) l'accento
diventa un po' piu' scuro, o, se e' molto chiaro, ci si scrive sopra in scuro."""
import sys
sys.dont_write_bytecode = True; sys.path.insert(0, sys.argv[1]); import tinte as T
ACCENTI = [("Zaffiro", 0x2B8ADA), ("Smeraldo", 0x10B981), ("Viola", 0x8B5CF6), ("Corallo", 0xF43F5E), ("Ambra", 0xF59E0B), ("Ghiaccio", 0x06B6D4), ("Grafite", 0x64748B)]
CHIARO = dict(SURFACE=0xF2F5FA, SURFACE_DIM=0xD8DEE8, BOX_LOWEST=0xFFFFFF, BOX_LOW=0xF6F8FB, BOX=0xE9EEF5, BOX_HIGH=0xE4E8F0, BOX_HIGHEST=0xDCE2EC, ON_SURFACE=0x161A24, ON_SURFACE_VAR=0x48526A, OUTLINE=0x6B7689,
              OUTLINE_VAR=0xC9D1DE, INV_SURFACE=0x1B1E26, ON_INV_SURFACE=0xF4F7FC, CARD=0xFFFFFF, THUMB=0xFFFFFF)
SCURO = dict(SURFACE=0x1B1E26, SURFACE_DIM=0x14161C, BOX_LOWEST=0x14161C, BOX_LOW=0x20242E, BOX=0x242936, BOX_HIGH=0x2A303E, BOX_HIGHEST=0x343C4E, ON_SURFACE=0xF4F7FC, ON_SURFACE_VAR=0xBCC4D3, OUTLINE=0x98A2B5,
             OUTLINE_VAR=0x394154, INV_SURFACE=0xF4F7FC, ON_INV_SURFACE=0x161A24, CARD=0x242936)
def finche(h, c, t, passo, fondi, minimo):      # il tono piu' vicino a t che si legge su tutti i fondi
    while 0 < t < 100:
        x = T.hct(h, c, t)
        if all(T.contrasto(x, f) >= minimo for f in fondi): return x
        t += passo
    raise SystemExit("nessun tono va bene")
def ruoli(col, scuro):
    h, c = T.cam(col); t = T.tono(col); i = T.TINTE if c < 18 else round((h-T.H0) % 360/(360/T.TINTE)) % T.TINTE; r = dict(T.ruoli(i, scuro)); r.update(SCURO if scuro else CHIARO)
    if t > 61: r["PRIMARY"], r["ON_PRIMARY"] = col, 0x0D1420
    else: r["PRIMARY"], r["ON_PRIMARY"] = finche(h, c, t, -.5, [0xFFFFFF], 4.5), 0xFFFFFF
    fondi = [r[k] for k in T.FONDI]
    r["ACCENT"] = finche(h, c, 80 if scuro else min(t, 45), 1 if scuro else -1, fondi+[r["PRIMARY_BOX"], r["SECONDARY_BOX"]], 4.5)
    r["ON_THUMB"] = r["ACCENT"] if not scuro else r["PRIMARY"]
    if scuro: r["THUMB"] = 0xFFFFFF; r["ON_THUMB"] = finche(h, c, 45, -1, [0xFFFFFF], 4.5)
    r["INV_PRIMARY"] = finche(h, c, 45 if scuro else 75, -1 if scuro else 1, [r["INV_SURFACE"]], 4.5)
    for k, a, b in (("ERROR", 25, 72), ("GOOD", 145, 48), ("WARN", 70, 60)): r[k] = finche(a, b if not scuro else b*.62, 80 if scuro else 40, 1 if scuro else -1, fondi+([r["SECONDARY_BOX"]] if k == "ERROR" else []), 4.5)
    r["ON_ERROR"] = 0x2B0605 if scuro else 0xFFFFFF
    return r
def icona(i, scuro): h = (T.H0+i*360/T.TINTE) % 360; return T.hct(h, 58, 43 if scuro else 49), 0xFFFFFF       # vive, col simbolo bianco
bad = 0; nomi = [n for n, _ in T.ruoli(0, 0)]; out = []
for n, col in ACCENTI:
    due = []
    for s in (0, 1):
        r = ruoli(col, s); due.append("{"+",".join(f"0x{r[k]:06x}" for k in nomi)+"}")
        for lista, m in ((T.TESTI, 4.5), (T.SIMBOLI, 3.0)):
            for a, b in lista:
                k = T.contrasto(r[a], r[b])
                if k < m: bad += 1; print(f"NO  {n} {'scuro' if s else 'chiaro'}: {a} su {b} {k:.2f} < {m}", file=sys.stderr)
    out.append(" {"+",\n  ".join(due)+"}")
for i in range(T.TINTE):
    for s in (0, 1):
        if T.contrasto(*icona(i, s)) < 4.5: bad += 1; print("NO  icona", i, s, round(T.contrasto(*icona(i, s)), 2), file=sys.stderr)
print("// generato da ../../gleam/tinte_gleam.py: non modificare a mano. I colori sono di GleamOS (licenza MIT, licenze/GleamOS-MIT.txt)")
print("static const char *const gl_nomi[] = {"+", ".join(f'"{n}"' for n, _ in ACCENTI)+"};")
print(f"static const unsigned gl_ruoli[{len(ACCENTI)}][2][C_N] = {{       // [accento][scuro]\n"+",\n".join(out)+"};")
print(f"static const unsigned gl_icone[{T.TINTE}][2][2] = {{"+",".join("{"+",".join("{0x%06x,0x%06x}" % icona(i, s) for s in (0, 1))+"}" for i in range(T.TINTE))+"};")
print(f"{len(ACCENTI)} accenti, {bad} contrasti sotto il minimo", file=sys.stderr); sys.exit(bad > 0)
