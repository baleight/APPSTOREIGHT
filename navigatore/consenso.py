"""consenso.py - il permesso di Google per le app dell'iPad (Posta, Agenda, Contatti, YouTube). E' facoltativo; che cosa serve lo dice GOOGLE.md.

    navigatore.py google FILE.json    usa il client scaricato dal tuo progetto Google
    navigatore.py google              dice se c'e', e come si fa
    navigatore.py google togli        lo dimentica (per togliere il permesso all'iPad: AppStorEight, Account, Scollega)

Il permesso si da' nella pagina di Google, nel Chrome dell'iPad: la password la vede solo lei. La risposta torna qui, su 127.0.0.1 (RFC 8252), con un
codice che vale una volta sola e che solo questo programma puo' usare (PKCE, RFC 7636). Quello che ne esce va all'iPad: sul PC non resta. Da qui non si
toglie mai niente a Google: revocare un gettone puo' annullare tutto il permesso, anche quello che l'iPad sta gia' usando."""
import base64, hashlib, hmac, html, http.client, http.server, json, os, re, secrets, socket, ssl, threading, time, urllib.parse as U

CLIENTE = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "navigatore", "google.json")
COSE = {"posta": "https://mail.google.com/", "agenda": "https://www.googleapis.com/auth/calendar.readonly", "contatti": "https://www.googleapis.com/auth/contacts.readonly", "youtube": "https://www.googleapis.com/auth/youtube.readonly"}
PORTE = (31325, 31326, 31327)                   # dove torna la risposta: di questo PC, Chrome puo' aprire solo queste
TITOLO = "Fatto - iPad"
ASPETTA = 900                                   # secondi per dare il permesso


# ------------------------------------------------------------------ il client: lo crea chi usa l'iPad, nel suo progetto. Non e' nostro e non si pubblica
def cliente():                                  # (nome, segreto), o None se non c'e'
    try:
        with open(CLIENTE, encoding="utf-8") as f: d = json.load(f)
        return _buono(d["cliente"], d["segreto"])
    except (OSError, ValueError, KeyError, TypeError): return None
def _buono(c, s):
    if not re.fullmatch(r"[\w.-]{5,200}\.apps\.googleusercontent\.com", c) or not re.fullmatch(r"[!-~]{5,200}", s): raise ValueError("non sono un client e un segreto di Google")
    return c, s
def salva(f):
    try:
        with open(f, encoding="utf-8") as g: d = json.load(g)
        if "installed" not in d: raise ValueError("è un client per siti web: ne serve uno di tipo «App desktop»" if "web" in d else "non è il file di un client di Google")
        c, s = _buono(d["installed"]["client_id"], d["installed"]["client_secret"])
    except (OSError, ValueError, KeyError, TypeError) as e: raise SystemExit(f"{f}: {'manca ' + str(e) if isinstance(e, KeyError) else e}")
    os.makedirs(os.path.dirname(CLIENTE), mode=0o700, exist_ok=True)
    with open(os.open(CLIENTE + "~", os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w", encoding="utf-8") as g: json.dump({"cliente": c, "segreto": s}, g)
    os.replace(CLIENTE + "~", CLIENTE)
    print(f"Fatto. Adesso, sull'iPad: AppStorEight, Account, «Nelle app dell'iPad», Collega.\nIl file che hai scaricato non serve più: puoi cancellarlo ({f}).")
def comando(a):
    if not a:
        print("Il client di Google c'è: sull'iPad apri AppStorEight, Account, «Nelle app dell'iPad»." if cliente() else __doc__.split("\n\n", 1)[1] + f"\n\nAdesso il client non c'è. I passi per crearlo sono in {os.path.join(os.path.dirname(os.path.abspath(__file__)), 'GOOGLE.md')}"); return
    if a == ["togli"]:
        if os.path.exists(CLIENTE): os.unlink(CLIENTE); print("Tolto. Se l'iPad è collegato resta collegato: si toglie da lì.")
        else: print("Non c'era.")
        return
    if len(a) != 1: raise SystemExit("navigatore.py google FILE.json")
    salva(a[0])


# ------------------------------------------------------------------ i gettoni
def chiedi(via, **q):                           # -> la risposta di Google; ValueError col motivo, da mostrare
    p = os.environ.get("NAVIGATORE_GOOGLE", "").split(":")          # solo per le prove, un Google finto: indirizzo, porta e certificato
    c = http.client.HTTPSConnection("oauth2.googleapis.com", timeout=20, context=ssl.create_default_context(cafile=p[2] if len(p) == 3 else None))
    if len(p) == 3: c._create_connection = lambda _, *a, **k: socket.create_connection((p[0], int(p[1])), *a, **k)
    try: c.request("POST", via, U.urlencode(q), {"Content-Type": "application/x-www-form-urlencoded"}); r = c.getresponse(); b = r.read(1 << 16)
    except (OSError, http.client.HTTPException) as e: raise ValueError("Il PC non riesce a parlare con Google") from e
    finally: c.close()
    try: d = json.loads(b)
    except ValueError: d = None
    if r.status != 200 or not isinstance(d, dict):
        e = d.get("error") if isinstance(d, dict) else None
        raise ValueError("Google non riconosce il client: rifai navigatore.py google sul PC" if e == "invalid_client" else f"Google ha risposto di no ({str(e)[:60] if e else r.status})")
    return d
def chi(d):                                     # l'indirizzo dell'account: sta nella carta d'identita' che accompagna i gettoni, arrivata dritta da Google
    try: p = d["id_token"].split(".")[1]; m = json.loads(base64.urlsafe_b64decode(p + "=" * (-len(p) % 4)))["email"]
    except (KeyError, IndexError, ValueError, TypeError, AttributeError): return ""
    return m if re.fullmatch(r"[^\s@]{1,64}@[^\s@]{1,190}", m) else ""


# ------------------------------------------------------------------ il consenso
class Consenso:
    """uno per volta: chi ascolta su 127.0.0.1, l'indirizzo della pagina di Google, e alla fine esito(self, errore, dati), chiamata da un altro filo"""
    def __init__(s, cl, cose, esito):
        s.cliente, s.cose, s.esito = cl, cose, esito; s.stato = secrets.token_urlsafe(24); s.chiave = secrets.token_urlsafe(48); s.fine = time.monotonic() + ASPETTA; s.usato = threading.Lock(); s.detto = "Non è ancora arrivato niente."; s.bene = False
        for p in PORTE:
            try: s.srv = http.server.ThreadingHTTPServer(("127.0.0.1", p), Ritorno); break
            except OSError: s.srv = None
        if not s.srv: raise OSError("nessuna porta libera")
        s.srv.daemon_threads = True; s.srv.consenso = s; s.qui = f"http://127.0.0.1:{p}/"; threading.Thread(target=s.srv.serve_forever, args=(.1,), daemon=True).start()
    def indirizzo(s):
        q = {"client_id": s.cliente[0], "redirect_uri": s.qui, "response_type": "code", "scope": " ".join(["openid", "email"] + [COSE[c] for c in s.cose]), "code_challenge_method": "S256", "state": s.stato, "access_type": "offline", "prompt": "consent",
             "code_challenge": base64.urlsafe_b64encode(hashlib.sha256(s.chiave.encode()).digest()).rstrip(b"=").decode()}
        return "https://accounts.google.com/o/oauth2/v2/auth?" + U.urlencode(q)
    def arriva(s, q):                           # la risposta di Google, che ha portato qui Chrome. Vale solo se ha lo stato che le avevamo dato: un altro sito non puo' farci collegare al suo account
        if not hmac.compare_digest(q.get("state", "").encode(), s.stato.encode()) or not s.usato.acquire(blocking=False): return
        try:
            if q.get("error") or not q.get("code"): raise ValueError("Permesso non dato" if q.get("error") in (None, "access_denied") else f"Google ha risposto di no ({q['error'][:60]})")
            d = chiedi("/token", client_id=s.cliente[0], client_secret=s.cliente[1], code=q["code"], code_verifier=s.chiave, grant_type="authorization_code", redirect_uri=s.qui)
            g, si = d.get("refresh_token"), str(d.get("scope", "")).split(); cose = [c for c in s.cose if COSE[c] in si]
            if not isinstance(g, str) or not re.fullmatch(r"[!-~]{10,1000}", g): raise ValueError("Google non ha dato un permesso che dura")
            if not cose: raise ValueError("Non hai spuntato nessuna voce: non c'è niente da collegare")
            s.bene, s.detto = True, "L'iPad è collegato" + (f" a {chi(d)}" if chi(d) else "") + ": " + ", ".join({"youtube": "YouTube"}.get(c, c.capitalize()) for c in cose) + "."; s.esito(s, None, {"cliente": s.cliente[0], "segreto": s.cliente[1], "gettone": g, "indirizzo": chi(d), "cose": cose})
        except ValueError as e: s.detto = str(e); s.esito(s, str(e), None)
    def chiudi(s):
        if s.srv: s.srv.shutdown(); s.srv.server_close(); s.srv = None

class Ritorno(http.server.BaseHTTPRequestHandler):
    timeout = 10                                # Chrome apre anche collegamenti di scorta, e non ci scrive niente
    def log_message(s, *a): pass                # nell'indirizzo c'e' il codice
    def do_GET(s):
        c = s.server.consenso; u = U.urlsplit(s.path)
        if s.headers.get("Host") != c.qui[7:-1] or u.path not in ("/", "/fatto"): return s.send_error(404)
        if u.path == "/":                       # il codice e' gia' stato usato, ma nella cronologia non serve: si passa a un'altra pagina
            c.arriva(dict(U.parse_qsl(u.query))); s.send_response(303); s.send_header("Location", "/fatto"); s.send_header("Referrer-Policy", "no-referrer"); s.send_header("Content-Length", "0"); s.end_headers(); return
        b = f"""<!doctype html><html lang=it><meta charset=utf-8><meta name=viewport content="width=device-width"><title>{TITOLO if c.bene else "Non collegato - iPad"}</title><style>body{{font:20px/1.5 system-ui,sans-serif;display:grid;place-content:center;min-height:90vh;margin:0 40px;text-align:center;color-scheme:light dark}}h1{{font-size:34px;font-weight:500;margin:0}}</style>
<h1>{"Fatto" if c.bene else "Non collegato"}</h1><p>{html.escape(c.detto)}<p>{"Torna su AppStorEight." if c.bene else "Per riprovare torna su AppStorEight."}""".encode()
        s.send_response(200); s.send_header("Content-Type", "text/html; charset=utf-8"); s.send_header("Content-Length", str(len(b))); s.send_header("Cache-Control", "no-store"); s.send_header("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'"); s.end_headers(); s.wfile.write(b)
