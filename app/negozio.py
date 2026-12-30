#!/usr/bin/env python3
"""negozio.py - prepara e pubblica le app di AppStorEight, o le mette su un iPad col cavo.

  negozio.py chiave FILE.h             crea la chiave per firmare, se non c'e', e scrive in FILE.h quella pubblica (browser/chiave.h del sistema)
  negozio.py pubblica APP ICONE NEGOZIO [ID...]     da APP/ID/ (compila.sh) e dalle schede (ID/scheda.txt) fa NEGOZIO/pacchetti/ID-VERSIONE.app,
                                       le icone e il catalogo firmato. ICONE: la cartella dei simboli (ipadui icone). Senza ID: tutte
  negozio.py sistema LINUX NEGOZIO     mette nel negozio il Linux che sta in LINUX (la cartella "sistema" di Linux per iPad 1): gli iPad che hanno
                                       lo stesso kernel si aggiornano da Internet, gli altri sanno che serve il PC. Le novita' si leggono da
                                       NOVITA, in SISTEMA: una riga sola
  negozio.py verifica NEGOZIO          controlla firma, pesi e impronte di tutto quello che c'e' in NEGOZIO
  negozio.py installa NEGOZIO [ID...]  mette le app sull'iPad collegato col cavo (Linux acceso), senza passare da Internet (--rifai: anche
                                       quelle che ha gia' in quella versione)
  negozio.py togli ID...               le toglie dall'iPad
  negozio.py elenco                    quelle che ci sono sull'iPad

SISTEMA e' la cartella "sorgenti" di Linux per iPad 1; se non si indica si cerca qui accanto.
Una versione gia' pubblicata non cambia piu': se il contenuto e' diverso serve un numero nuovo in scheda.txt (--rifai la sostituisce lo
stesso, finche' nessuno l'ha scaricata). La chiave privata sta in ~/.config/appstoreight/chiave.pem (o in NEGOZIO_CHIAVE): chi la
perde non puo' piu' pubblicare aggiornamenti per gli iPad che hanno quella pubblica; chi la trova puo' farlo al posto suo."""
import base64, glob, gzip, hashlib, io, os, re, socket, struct, subprocess, sys, tarfile, tempfile, time, zlib
QUI = os.path.dirname(os.path.abspath(__file__)); SIS = os.environ.get("SISTEMA") or next((os.path.dirname(os.path.dirname(p)) for d in ("..", "../../*/sorgenti", "../../*") for p in sorted(glob.glob(f"{QUI}/{d}/desktop/moduli.py"))), "")
CHIAVE = os.environ.get("NEGOZIO_CHIAVE") or os.path.expanduser("~/.config/appstoreight/chiave.pem")
LATO = 52; MAX = 32 << 20                        # LATO: dei simboli delle app (desktop/tema.h: ICON)
def sha(b): return hashlib.sha256(b).hexdigest()
def leggi(p, m="rb"):
    with open(p, m, **({} if "b" in m else {"encoding": "utf-8"})) as f: return f.read()
def scrivi(p, b):
    with open(p+"~", "wb") as f: f.write(b)
    os.replace(p+"~", p)
def righe(t): return [(l.split(" ", 1)+[""])[:2] for l in t.split("\n") if l]
def api(): return int(re.search(r"^#define APP_API (\d+)", leggi(os.environ.get("APP_H") or SIS+"/desktop/app.h", "r"), re.M).group(1))
def versione(v): return tuple(int(x or 0) for x in re.sub(r"[^\d.]", "", v).split("."))

# ---------------------------------------------------------------- firma
def openssl(*a, **k): return subprocess.run(["openssl", *a], capture_output=True, check=True, **k).stdout
def chiave(uscita):
    if not os.path.exists(CHIAVE):
        os.makedirs(os.path.dirname(CHIAVE), mode=0o700, exist_ok=True); v = os.umask(0o077)
        try: openssl("genpkey", "-algorithm", "ed25519", "-out", CHIAVE)
        finally: os.umask(v)
        print(f"Chiave nuova in {CHIAVE}: fanne una copia al sicuro.")
    k = pubblica_di(); r = [", ".join(f"0x{b:02x}" for b in k[i:i+16]) for i in (0, 16)]; t = leggi(uscita, "r") if os.path.exists(uscita) else "static const unsigned char ng_key[32] = {};\n"
    n = re.sub(r"(ng_key\[32\] = \{)[^}]*\}", lambda m: m.group(1)+"\n\t"+",\n\t".join(r)+"}", t)
    if n != t: scrivi(uscita, n.encode())
    print("Chiave pubblica: "+k.hex())
def pubblica_di(): return openssl("pkey", "-in", CHIAVE, "-pubout", "-outform", "DER")[-32:]
def firma(b):                                   # openssl vuole un file vero, per Ed25519
    with tempfile.NamedTemporaryFile() as f: f.write(b); f.flush(); return base64.b64encode(openssl("pkeyutl", "-sign", "-inkey", CHIAVE, "-rawin", "-in", f.name)).decode()
def firmato(b, f, pub):
    with tempfile.TemporaryDirectory() as d:
        scrivi(d+"/k", bytes.fromhex("302a300506032b6570032100")+pub); scrivi(d+"/f", base64.b64decode(f)); scrivi(d+"/b", b)
        return subprocess.run(["openssl", "pkeyutl", "-verify", "-pubin", "-inkey", d+"/k", "-keyform", "DER", "-rawin", "-in", d+"/b", "-sigfile", d+"/f"], capture_output=True).returncode == 0

# ---------------------------------------------------------------- pacchetti
def png(w, h, m):                               # m: un byte di opacita' per punto; il colore non conta, lo mette l'iPad
    r = bytearray(2*w*h); r[1::2] = m; pezzo = lambda t, d: struct.pack(">I", len(d))+t+d+struct.pack(">I", zlib.crc32(t+d))
    return b"\x89PNG\r\n\x1a\n"+pezzo(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 4, 0, 0, 0))+pezzo(b"IDAT", zlib.compress(b"".join(b"\0"+bytes(r[y*w*2:(y+1)*w*2]) for y in range(h)), 9))+pezzo(b"IEND", b"")
def pacchetto(cart, i, s, n):                   # sempre gli stessi byte, se il contenuto e' lo stesso
    f = {"app.txt": (f"app {i}\nnome {s['nome']}\nversione {s['versione']}\napi {n}\nbreve {s['breve']}\n").encode()}; vuole = [i+".mod"]+s.get("programmi", "").split()
    dati = sorted(os.listdir(f"{QUI}/{i}/{s['dati']}")) if s.get("dati") else []; vuole += dati      # immagini e altri file dell'app, da una sua cartella
    for x in vuole:
        if not os.path.isfile(f"{cart}/{x}"): sys.exit(f"{i}: manca {cart}/{x}: lancia compila.sh")
    if os.path.exists(f"{QUI}/{i}/motore.c"): vuole.append("motore.mod")
    for x in vuole: f[x] = leggi(f"{cart}/{x}")
    b = io.BytesIO()
    with gzip.GzipFile("", "wb", 9, b, mtime=0) as z, tarfile.open(fileobj=z, mode="w", format=tarfile.USTAR_FORMAT) as t:
        for k in sorted(f): e = tarfile.TarInfo(k); e.size = len(f[k]); e.mode = 0o644 if k.endswith((".txt", ".mod")) or k in dati else 0o755; t.addfile(e, io.BytesIO(f[k]))
    return b.getvalue()
def catalogo(t):                                # testo -> (testa, {id: campi}); None se non c'e' o non e' suo
    t = t[:t.rindex("firma ")] if "\nfirma " in t else t; b = [dict(righe(x)) for x in t.split("\n\n")]
    return b[0], {x["app"]: x for x in b[1:] if "app" in x}
def testa_os(t): return "".join(f"{k} {t[k]}\n" for k in ("os", "osnovita") if t.get(k))        # Linux: i sistemi vecchi non guardano queste righe
def chiudi(negozio, testa, icone, corpo, prima):       # il numero sale e il catalogo si firma, ma solo se e' cambiato qualcosa
    fatto = lambda serie, data: f"AppStorEight 1\nserie {serie}\ndata {data}\nicone {icone}\n{testa_os(testa)}{corpo}"
    if prima and fatto(testa["serie"], testa["data"]) == prima[:prima.rindex("firma ")]: print("Niente di nuovo da pubblicare."); return False
    t = fatto(int(testa.get("serie", 0))+1, time.strftime("%Y-%m-%d")).encode(); scrivi(negozio+"/catalogo", t+f"firma {firma(t)}\n".encode()); return True
def sistema(linux, negozio, rifai):
    sys.path.insert(0, SIS); import initramfs
    if not os.path.exists(negozio+"/catalogo"): sys.exit("Prima si pubblicano le app.")
    prima = leggi(negozio+"/catalogo", "r"); testa, _ = catalogo(prima); v, nuc, b = initramfs.pacchetto(linux+"/initramfs.cpio.xz"); f = f"pacchetti/sistema-{v}.tar.gz"; vero = sha(leggi(linux+"/zImage")+leggi(linux+"/k48ap.dtb"))[:16]
    if v != leggi(linux+"/VERSIONE", "r").strip() or nuc != vero or not re.fullmatch(r"\d+(\.\d+)*", v): sys.exit("Versione o kernel non sono quelli dell'initramfs: rifai build-sistema.sh")
    if len(b) > MAX: sys.exit("sistema: troppo grande")
    if testa.get("os") and versione(v) < versione(testa["os"].split()[0]): sys.exit(f"Linux {testa['os'].split()[0]} e' gia' pubblicato, e' piu' nuovo del {v}")
    if os.path.exists(f"{negozio}/{f}") and leggi(f"{negozio}/{f}") != b and not rifai: sys.exit(f"Linux {v} e' cambiato ma la versione no: alza VERSIONE, o usa --rifai se non l'ha ancora scaricato nessuno.")
    nov = leggi(SIS+"/NOVITA", "r").strip() if os.path.exists(SIS+"/NOVITA") else ""
    if "\n" in nov or len(nov.encode()) > 900: sys.exit("NOVITA: una riga sola, corta")
    scrivi(f"{negozio}/{f}", b); testa.update(os=f"{v} {nuc} {len(b)} {sha(b)} {f}", osnovita=nov)
    if chiudi(negozio, testa, testa["icone"], prima[prima.index("\n\n")+1:prima.rindex("firma ")], prima): verifica(negozio)
def pubblica(app, icone, negozio, ids, rifai):
    tutte = sorted(d for d in os.listdir(QUI) if os.path.isfile(f"{QUI}/{d}/scheda.txt")); n = api(); os.makedirs(negozio+"/pacchetti", exist_ok=True)
    prima = leggi(negozio+"/catalogo", "r") if os.path.exists(negozio+"/catalogo") else ""; testa, vecchie = catalogo(prima) if prima else ({}, {}); voci = []; disegni = []; male = []; nuove = 0
    for i in tutte:
        s = dict(righe(leggi(f"{QUI}/{i}/scheda.txt", "r"))); nome = f"pacchetti/{i}-{s['versione']}.app"; v = vecchie.get(i)
        if i == "sistema" or not re.fullmatch(r"[a-z0-9]{1,23}", i) or not re.fullmatch(r"\d+(\.\d+)*", s["versione"]) or len(s["nome"].encode()) > 31 or not re.fullmatch(r"\d+(\.\d+)*", s.get("sistema", "1")): sys.exit(f"{i}: id, nome, versione o sistema non validi")
        d = leggi(f"{icone}/{i}.icona"); assert len(d) == 1+LATO*LATO, i; disegni.append(d[1:]); icona = {"icona": len(disegni)-1, "tinta": d[0]}
        if ids and i not in ids:
            if v: voci.append({**v, **icona})
            continue
        b = pacchetto(f"{app}/{i}", i, s, n); f = f"{negozio}/{nome}"
        if len(b) > MAX: sys.exit(f"{i}: troppo grande")
        if os.path.exists(f) and leggi(f) != b:
            if not rifai: male.append(f"{i} {s['versione']}"); continue
        nuove += not os.path.exists(f)
        if v and versione(s["versione"]) < versione(v["versione"]): sys.exit(f"{i}: la {v['versione']} e' gia' pubblicata, e' piu' nuova della {s['versione']}")
        scrivi(f, b); voci.append({"app": i, "nome": s["nome"], "versione": s["versione"], "api": n, **({"sistema": s["sistema"]} if s.get("sistema") else {}), "file": nome, "peso": len(b), "sha256": sha(b), **icona, "breve": s["breve"], "testo": s["testo"], **({"novita": s["novita"]} if s.get("novita") else {})})
    if male: sys.exit("Il contenuto e' cambiato ma la versione no: "+", ".join(male)+". Alza \"versione\" nella scheda, o usa --rifai se non l'ha ancora scaricata nessuno.")
    gen = os.path.join(os.path.dirname(os.path.abspath(app)), "gen")     # il sistema si impegna a non cambiare quello che queste app usano
    if (nuove or rifai) and SIS and os.path.exists(gen+"/ipadui.h") and subprocess.run([sys.executable, "-I", SIS+"/desktop/moduli.py", "patto", gen, SIS+"/desktop/patto.txt", *(f"{QUI}/{i}" for i in tutte)]).returncode: sys.exit(1)
    im = png(LATO, LATO*len(disegni), b"".join(disegni)); ni = f"icone-{sha(im)[:10]}.png"; scrivi(f"{negozio}/{ni}", im)
    corpo = "".join("\n"+"".join(f"{k} {x}\n" for k, x in v.items()) for v in sorted(voci, key=lambda v: v["app"]))
    if not chiudi(negozio, testa, f"{ni} {len(im)} {sha(im)}", corpo, prima): return
    for x in os.listdir(negozio):
        if re.fullmatch(r"icone-\w+\.png", x) and x != ni: os.unlink(f"{negozio}/{x}")
    verifica(negozio)
def verifica(negozio, pub=None):
    t = leggi(negozio+"/catalogo"); k = t.rindex(b"\nfirma ")+1
    if not firmato(t[:k], t[k+6:].decode().strip(), pub or pubblica_di()): sys.exit("La firma del catalogo non e' giusta.")
    testa, app = catalogo(t.decode()); n, l, h = testa["icone"].split(); b = leggi(f"{negozio}/{n}")
    if len(b) != int(l) or sha(b) != h: sys.exit("Le icone non sono quelle del catalogo.")
    for i, v in app.items():
        b = leggi(f"{negozio}/{v['file']}")
        if len(b) != int(v["peso"]) or sha(b) != v["sha256"]: sys.exit(f"{i}: il pacchetto non e' quello del catalogo.")
    if testa.get("os"):
        v, _, l, h, f = testa["os"].split(); b = leggi(f"{negozio}/{f}")
        if len(b) != int(l) or sha(b) != h: sys.exit("Linux: il pacchetto non e' quello del catalogo.")
    print(f"Catalogo numero {testa['serie']}: {'Linux '+testa['os'].split()[0]+', ' if testa.get('os') else ''}{len(app)} app, {sum(int(v['peso']) for v in app.values())/1e6:.1f} MB, tutto a posto."); return app

# ---------------------------------------------------------------- col cavo
IP, PORTA = "192.168.7.2", 5558
def ipad(cmd, attesa=30):                       # una riga sola: l'eco resta prima di INIZIO
    try: s = socket.create_connection((IP, 23), timeout=5)
    except OSError: sys.exit("L'iPad non risponde: serve Linux acceso e il cavo USB collegato.")
    s.settimeout(.5); time.sleep(.4); b = b""; fine = time.time()+attesa; s.sendall(("echo INI''ZIO; "+cmd+"; echo FI''NE\n").encode())
    while b"FINE\r\n" not in b[-400:] and time.time() < fine:
        try: b += s.recv(1 << 16) or b"FINE\r\n"
        except socket.timeout: pass
        except ConnectionError: break
    s.close(); b = b.replace(b"\r\n", b"\n")
    if b"ACCESSO SPENTO" in b: sys.exit("Sull'iPad l'accesso dal PC e' spento: accendilo in Rete, poi riprova.")
    if b"INIZIO\n" not in b or b"FINE\n" not in b: sys.exit("L'iPad non ha risposto in tempo: riprova.")
    return b[b.index(b"INIZIO\n")+7:b.rindex(b"FINE\n")].decode("utf-8", "replace").strip()
def manda(b, dove):
    ipad(f"(/bin/busybox nc -l -s {IP} -p {PORTA} >{dove}) </dev/null >/dev/null 2>&1 & true"); time.sleep(.3); s = socket.create_connection((IP, PORTA), 5); s.sendall(b); s.shutdown(socket.SHUT_WR); s.settimeout(20)
    try: s.recv(1)
    except OSError: pass
    s.close()
    if ipad(f"/bin/busybox sha256sum <{dove} | /bin/busybox cut -c1-64") != sha(b): sys.exit("La copia non e' arrivata intera: riprova.")
def installa(negozio, ids, rifai=False):
    app = verifica(negozio); ids = ids or sorted(app); male = [i for i in ids if i not in app]
    if male: sys.exit("Nel negozio non ci sono: "+", ".join(male))
    if ipad("[ -x /bin/app ] && echo si") != "si": sys.exit("Questo Linux non ha ancora AppStorEight: aggiornalo prima.")
    ci = dict(l.split(" ")[:2] for l in ipad("/bin/app elenco").split("\n") if " " in l)
    for i in ids:
        v = app[i]
        if ci.get(i) == v["versione"] and not rifai: print(f"  {v['nome']}: c'e' gia'"); continue
        manda(leggi(f"{negozio}/{v['file']}"), "/tmp/cavo.app"); r = ipad("/bin/app installa /tmp/cavo.app; /bin/busybox rm -f /tmp/cavo.app", 60)
        if r.split("\n")[-1] != v["nome"]: sys.exit(f"{v['nome']}: {r}")
        print(f"  {v['nome']} {v['versione']}: installata")
    print("Salvo nella memoria interna..."); ipad("/bin/memo salva >/dev/null 2>&1", 120); print("  "+stato())
def stato(): r = (ipad("/bin/busybox cat /tmp/app.stato 2>/dev/null") or "assente 0 0").split(); return f"app nella memoria interna: {int(r[1])/1e6:.1f} di {int(r[2])/1e6:.1f} MB" if r[0] == "ok" else "ATTENZIONE: le app non sono salvate nella memoria interna ("+r[0]+"), al riavvio spariscono"
def main():
    a = sys.argv[1:]; rifai = "--rifai" in a; a = [x for x in a if x != "--rifai"]; c = a[0] if a else ""
    if c == "chiave" and len(a) == 2: chiave(a[1])
    elif c == "pubblica" and len(a) > 3: pubblica(a[1], a[2], a[3], a[4:], rifai)
    elif c == "sistema" and len(a) == 3: sistema(a[1], a[2], rifai)
    elif c == "verifica" and len(a) == 2: verifica(a[1])
    elif c == "installa" and len(a) > 1: installa(a[1], a[2:], rifai)
    elif c == "togli" and len(a) > 1:
        for i in a[1:]: r = ipad("/bin/app togli "+re.sub(r"[^a-z0-9]", "", i)); print(f"  {i}: {r or 'tolta'}")
        ipad("/bin/memo salva >/dev/null 2>&1", 120); print("  "+stato())
    elif c == "elenco": print(ipad("/bin/app elenco") or "Nessuna."); print(stato())
    else: sys.exit(__doc__)
if __name__ == "__main__": main()
