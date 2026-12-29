"""schermo.py - uno schermo Wayland privato: Chrome ci gira dentro come un browser qualsiasi, e quello che disegna va sull'iPad.

Niente --headless e niente porta di controllo: per i siti e' un Chrome normale, e l'accesso a Google lo vuole cosi'. Sul PC non compare nessuna
finestra: il socket e' solo suo. Da qui escono i rettangoli cambiati, ed entrano tocchi, testo e tasti.
Tutto in un filo solo: chi lo usa (navigatore.py) aspetta sui descrittori() e chiama leggi(fd); battito() dice a Chrome di disegnare il prossimo fotogramma.
Solo la libreria di Python, piu' libpixman e libturbojpeg, che ci sono gia' dove c'e' un ambiente grafico.  GPL-2.0 o successiva."""
import array, collections, ctypes, ctypes.util, mmap, os, socket, struct, tempfile, time

# I messaggi di Wayland che servono: interfaccia|richieste|eventi, col tipo di ogni argomento (n: oggetto nuovo, N: nuovo di tipo qualsiasi, h: un file)
TABELLA = """
wl_display|sync:n>wl_callback get_registry:n>wl_registry|error:ous delete_id:u
wl_registry|bind:uN|global:usu global_remove:u
wl_callback||done:u
wl_compositor|create_surface:n>wl_surface create_region:n>wl_region release:|
wl_shm_pool|create_buffer:niiiiu>wl_buffer destroy: resize:i|
wl_shm|create_pool:nhi>wl_shm_pool release:|format:u
wl_buffer|destroy:|release:
wl_data_offer|accept:us receive:sh destroy: finish: set_actions:uu|offer:s source_actions:u action:u
wl_data_source|offer:s destroy: set_actions:u|target:s send:sh cancelled: dnd_drop_performed: dnd_finished: action:u
wl_data_device|start_drag:ooou set_selection:ou release:|data_offer:n>wl_data_offer enter:uoffo leave: motion:uff drop: selection:o
wl_data_device_manager|create_data_source:n>wl_data_source get_data_device:no>wl_data_device release:|
wl_surface|destroy: attach:oii damage:iiii frame:n>wl_callback set_opaque_region:o set_input_region:o commit: set_buffer_transform:i set_buffer_scale:i damage_buffer:iiii offset:ii get_release:n>wl_callback|enter:o leave:o preferred_buffer_scale:i preferred_buffer_transform:u
wl_seat|get_pointer:n>wl_pointer get_keyboard:n>wl_keyboard get_touch:n>wl_touch release:|capabilities:u name:s
wl_pointer|set_cursor:uoii release:|enter:uoff leave:uo motion:uff button:uuuu axis:uuf frame: axis_source:u axis_stop:uu axis_discrete:ui axis_value120:ui axis_relative_direction:uu warp:ff
wl_keyboard|release:|keymap:uhu enter:uoa leave:uo key:uuuu modifiers:uuuuu repeat_info:ii
wl_touch|release:|down:uuoiff up:uui motion:uiff frame: cancel: shape:iff orientation:if
wl_output|release:|geometry:iiiiissi mode:uiii done: scale:i name:s description:s
wl_region|destroy: add:iiii subtract:iiii|
wl_subcompositor|destroy: get_subsurface:noo>wl_subsurface|
wl_subsurface|destroy: set_position:ii place_above:o place_below:o set_sync: set_desync:|
xdg_wm_base|destroy: create_positioner:n>xdg_positioner get_xdg_surface:no>xdg_surface pong:u|ping:u
xdg_positioner|destroy: set_size:ii set_anchor_rect:iiii set_anchor:u set_gravity:u set_constraint_adjustment:u set_offset:ii set_reactive: set_parent_size:ii set_parent_configure:u|
xdg_surface|destroy: get_toplevel:n>xdg_toplevel get_popup:noo>xdg_popup set_window_geometry:iiii ack_configure:u|configure:u
xdg_toplevel|destroy: set_parent:o set_title:s set_app_id:s show_window_menu:ouii move:ou resize:ouu set_max_size:ii set_min_size:ii set_maximized: unset_maximized: set_fullscreen:o unset_fullscreen: set_minimized:|configure:iia close: configure_bounds:ii wm_capabilities:a
xdg_popup|destroy: grab:ou reposition:ou|configure:iiii popup_done: repositioned:u
zwp_text_input_v3|destroy: enable: disable: set_surrounding_text:sii set_text_change_cause:u set_content_type:uu set_cursor_rectangle:iiii commit: set_available_actions:a show_input_panel: hide_input_panel:|enter:o leave:o preedit_string:sii commit_string:s delete_surrounding_text:uu done:u action:uu language:s preedit_hint:uuu
zwp_text_input_manager_v3|destroy: get_text_input:no>zwp_text_input_v3|
zxdg_decoration_manager_v1|destroy: get_toplevel_decoration:no>zxdg_toplevel_decoration_v1|
zxdg_toplevel_decoration_v1|destroy: set_mode:u unset_mode:|configure:u
"""

def _legge():
    p = {}
    for r in TABELLA.split("\n"):
        if not r: continue
        n, ric, ev = r.split("|"); q = []
        for x in ric.split():
            a, _, nuovo = x.partition(">"); a, f = a.split(":"); q.append((a, f, nuovo))
        p[n] = (q, {a.split(":")[0]: (k, a.partition(">")[0].split(":")[1]) for k, a in enumerate(ev.split())})
    return p
P = _legge()
GLOBALI = [("wl_compositor", 5), ("wl_subcompositor", 1), ("wl_shm", 1), ("wl_output", 4), ("wl_seat", 7), ("xdg_wm_base", 3), ("wl_data_device_manager", 3), ("zwp_text_input_manager_v3", 1), ("zxdg_decoration_manager_v1", 1)]
SCOPO = ["normale", "alfabeto", "cifre", "numero", "telefono", "url", "email", "nome", "password", "pin", "data", "ora", "dataora", "terminale"]
TESTI = ("text/plain;charset=utf-8", "UTF8_STRING", "text/plain")


def _libreria(*nomi):
    for n in nomi:
        for f in (ctypes.util.find_library(n), f"lib{n}.so.0"):
            try:
                if f: return ctypes.CDLL(f)
            except OSError: pass
    raise SystemExit(f"Manca la libreria {nomi[0]}: su Debian e Ubuntu e' nel pacchetto {dict(turbojpeg='libturbojpeg0').get(nomi[0], 'libpixman-1-0')}, su Arch in {dict(turbojpeg='libjpeg-turbo').get(nomi[0], 'pixman')}.")
pix = _libreria("pixman-1")
pix.pixman_image_create_bits.restype = ctypes.c_void_p
pix.pixman_image_create_bits.argtypes = [ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_void_p, ctypes.c_int]
pix.pixman_image_composite32.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p] + [ctypes.c_int32] * 8
pix.pixman_image_unref.argtypes = [ctypes.c_void_p]
ARGB, XRGB = 0x20028888, 0x20020888
SOPRA, COPIA = 3, 1

# La tastiera che si dichiara a Chrome: solo i tasti che non sono testo (il testo entra com'e', da scrivi()) e le lettere delle scorciatoie. I numeri sono quelli di evdev piu' 8
KEYMAP = """xkb_keymap {
xkb_keycodes "k" { minimum = 8; maximum = 255; <ESC>=9; <BKSP>=22; <TAB>=23; <RTRN>=36; <LCTL>=37; <LFSH>=50; <SPCE>=65; <LALT>=64; <AC01>=38; <AB03>=54; <AB04>=55; <AD05>=28; <AD03>=26; <AC04>=41; <AB02>=53; <AD04>=27; <AD02>=25; <AC09>=46;
 <AE10>=19; <AE11>=20; <AE12>=21; <HOME>=110; <UP>=111; <PGUP>=112; <LEFT>=113; <RGHT>=114; <END>=115; <DOWN>=116; <PGDN>=117; <DELE>=119; <FK05>=71; <FK06>=72; <FK11>=95; };
xkb_types "k" { type "ONE_LEVEL" { modifiers = none; map[none] = Level1; level_name[Level1] = "Any"; };
 type "ALPHABETIC" { modifiers = Shift+Lock; map[Shift] = Level2; map[Lock] = Level2; level_name[Level1] = "Base"; level_name[Level2] = "Caps"; };
 type "TWO_LEVEL" { modifiers = Shift; map[Shift] = Level2; level_name[Level1] = "Base"; level_name[Level2] = "Shift"; }; };
xkb_compatibility "k" { interpret Any+AnyOf(all) { action = SetMods(modifiers=modMapMods,clearLocks); }; };
xkb_symbols "k" { key <ESC> {[Escape]}; key <BKSP> {[BackSpace]}; key <TAB> {[Tab]}; key <RTRN> {[Return]}; key <LCTL> {[Control_L]}; key <LFSH> {[Shift_L]}; key <LALT> {[Alt_L]}; key <SPCE> {[space]};
 key <AC01> {[a,A]}; key <AB03> {[c,C]}; key <AB04> {[v,V]}; key <AD05> {[t,T]}; key <AD03> {[e,E]}; key <AC04> {[f,F]}; key <AB02> {[x,X]}; key <AD04> {[r,R]}; key <AD02> {[w,W]}; key <AC09> {[l,L]};
 key <AE10> {[0]}; key <AE11> {[minus]}; key <AE12> {[plus]};
 key <HOME> {[Home]}; key <UP> {[Up]}; key <PGUP> {[Prior]}; key <LEFT> {[Left]}; key <RGHT> {[Right]}; key <END> {[End]}; key <DOWN> {[Down]}; key <PGDN> {[Next]}; key <DELE> {[Delete]}; key <FK05> {[F5]}; key <FK06> {[F6]}; key <FK11> {[F11]};
 modifier_map Control { <LCTL> }; modifier_map Shift { <LFSH> }; modifier_map Mod1 { <LALT> }; }; };"""
MAIUSC, CTRL, ALT = 1, 4, 8
TASTI = {"indietro": (105, ALT), "avanti": (106, ALT), "ricarica": (63, 0), "indirizzo": (38, CTRL), "scheda": (20, CTRL), "chiudi": (17, CTRL), "cancella": (14, 0), "invio": (28, 0), "tab": (15, 0), "esc": (1, 0), "canc": (111, 0),
         "sinistra": (105, 0), "destra": (106, 0), "su": (103, 0), "giu": (108, 0), "inizio": (102, 0), "fine": (107, 0), "paginasu": (104, 0), "paginagiu": (109, 0), "tutto": (30, CTRL), "copia": (46, CTRL), "taglia": (45, CTRL),
         "incolla": (47, CTRL), "cerca": (33, CTRL), "piu": (13, CTRL), "meno": (12, CTRL), "normale": (11, CTRL), "intero": (87, 0), "riapri": (20, CTRL | MAIUSC), "riquadro": (64, 0), "maiusc": (42, 0)}


class Ogg:                                      # un oggetto di Wayland: numero, interfaccia, versione
    def __init__(s, id, i, v): s.id, s.i, s.v = id, i, v


class Sup:
    """una superficie: la copia dei suoi pixel, dove sta, chi ci sta sopra"""
    def __init__(s, o, c):
        s.o, s.c = o, c; s.w = s.h = s.x = s.y = 0; s.mem = s.img = s.ruolo = s.padre = s.geo = s.buf = s.dentro = None; s.figli, s.danni, s.cb, s.pronti = [], [], [], []
        s.nuovo = s.mappata = s.detto = s.pieno = False; s.titolo = ""
    def radice(s): return s.padre.radice() if s.ruolo == "sotto" and s.padre else s


class Schermo:
    def __init__(s, w, h, via, registro=None, topo=False):
        s.topo, s.punta, s.gesto, s.presi = topo, None, None, set()          # topo: a chi le dita non le capisce (Geary) si fa credere che sia un mouse
        s.via, s.reg, s.ser, s.titolo, s.campo, s.fk, s.mio, s.suo = via, registro, 0, "", None, None, None, None
        s.barra = 0; s.sporco, s.top, s.pop, s.clienti, s.dita, s.lettori, s.guasti = [], [], [], [], {}, {}, collections.deque(maxlen=50); s.stat = collections.Counter(); s.ignorati = collections.Counter()
        s.su_titolo = s.su_campo = s.su_copia = s.su_pieno = lambda *a: None          # chi vuole sapere: il titolo, il campo in cui si scrive, il testo copiato, la pagina a tutto schermo
        s._foglio(w, h)
        try: os.unlink(via)
        except FileNotFoundError: pass
        s.srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); v = os.umask(0o177); s.srv.bind(via); os.umask(v); s.srv.listen(8); s.srv.setblocking(False)

    def _foglio(s, w, h):
        s.W, s.H = w, h; s.px = bytearray(w * h * 4); s.c_px = (ctypes.c_char * len(s.px)).from_buffer(s.px); s.base = ctypes.addressof(s.c_px)
        s.img = pix.pixman_image_create_bits(XRGB, w, h, s.base, w * 4)

    # ---- quello che usa navigatore.py
    def descrittori(s): return [s.srv.fileno()] + [c.k.fileno() for c in s.clienti] + list(s.lettori)

    def leggi(s, fd):
        if fd == s.srv.fileno():
            try: k, _ = s.srv.accept()
            except OSError: return
            k.settimeout(2); s.clienti.append(Cliente(s, k)); return
        if fd in s.lettori: s._copiato(fd); return
        for c in s.clienti:
            if c.k.fileno() == fd: c.leggi(); return

    def aspetta(s): return any(u.pronti for c in s.clienti for u in c.sup.values())      # Chrome vorrebbe disegnare
    def battito(s):
        t = s.ms()
        for c in list(s.clienti):
            for u in list(c.sup.values()):
                if u.pronti:
                    for cb in u.pronti: c.ev(cb, "done", t); c.libera(cb.id)
                    u.pronti = []
            c.svuota()

    def prendi(s): r, s.sporco = s.sporco, []; return r
    def tutto(s): s.sporco = [(0, 0, s.W, s.H)]

    # un dito che diventa un mouse: toccare e' un clic, strisciare e' la rotella, tenere fermo e' il tasto destro
    def _punta(s, x, y):                        # il puntatore va li': -> (la connessione, il suo puntatore), o None
        u, ox, oy = s.sotto(x, y); p = s.punta
        if p and (p not in p.c.sup.values()): p = s.punta = None
        if p and p is not u and (o := p.c.primo("wl_pointer")): p.c.ev(o, "leave", s.serie(), p.o.id); p.c.ev(o, "frame"); p.c.svuota()
        s.punta = u
        if not u or not (o := u.c.primo("wl_pointer")): return None
        if p is not u: u.c.ev(o, "enter", s.serie(), u.o.id, x - ox, y - oy)
        u.c.ev(o, "motion", s.ms(), x - ox, y - oy); u.c.ev(o, "frame"); return u, o
    def menu(s): return any(u in s.presi for u in s.pop)          # un menu aperto; le scritte che spuntano accanto ai pulsanti non lo sono
    def _topo(s, tipo, n, x, y):
        if n: return False                      # il secondo dito non serve
        if tipo == "g":
            u = s.sotto(x, y)[0]; s.gesto = None
            if not u: return False
            if s.menu() and u.radice() not in s.pop: s.chiudi_pop()
            else: s.gesto = [x, y, x, y, time.monotonic(), False]
            return True
        g = s.gesto
        if not g: return False
        if tipo == "x": s.gesto = None; tipo = "s"; g[4] = None
        if tipo == "m" and not g[5] and max(abs(x - g[0]), abs(y - g[1])) > 10: g[5] = s._punta(g[0], g[1]) or (None, None); g[2:4] = x, y; return True
        if g[5]:
            u, o = g[5]
            if not u or u not in u.c.sup.values(): return False
            c = u.c
            if tipo == "m":
                k = 10 / max(100, min(u.h, s.H) - 46) ** (2 / 3); c.ev(o, "axis_source", 1)          # GTK moltiplica per l'altezza elevata a 2/3: cosi' la pagina sta sotto il dito
                for a, d in ((0, g[3] - y), (1, g[2] - x)):
                    if d: c.ev(o, "axis", s.ms(), a, d * k)
                g[2:4] = x, y
            else: s.gesto = None; c.ev(o, "axis_source", 1); c.ev(o, "axis_stop", s.ms(), 0); c.ev(o, "axis_stop", s.ms(), 1)          # il resto dello slancio lo fa lui
            c.ev(o, "frame"); c.svuota(); return True
        if tipo == "s":
            s.gesto = None
            if g[4] is None or not (p := s._punta(g[0], g[1])): return False
            u, o = p; c = u.c; s.fuoco(u); b = 273 if time.monotonic() - g[4] > .55 else 272
            for giu in (1, 0): c.ev(o, "button", s.serie(), s.ms(), b, giu); c.ev(o, "frame")
            c.ev(o, "leave", s.serie(), u.o.id); c.ev(o, "frame"); s.punta = None; c.svuota()           # il dito non resta li' sopra: niente scritte che spuntano, ne' righe accese
        return True

    def tocco(s, tipo, n, x, y):                # tipo: g(iu), m(uovi), s(u), x (non era per lui)
        if s.topo: return s._topo(tipo, n, x, y)
        if tipo == "g":
            u, ox, oy = s.sotto(x, y)
            if not u: return False
            if s.pop and u.radice() not in s.pop: s.chiudi_pop()         # un tocco fuori chiude il menu
            s.dita[n] = (u, ox, oy)
        elif n not in s.dita: return False
        u, ox, oy = s.dita[n]; c = u.c; t = c.primo("wl_touch")
        if tipo == "s": del s.dita[n]
        if not t or c not in s.clienti: return False
        if tipo == "g": c.ev(t, "down", s.serie(), s.ms(), u.o.id, n, x - ox, y - oy); s.fuoco(u)
        elif tipo == "m": c.ev(t, "motion", s.ms(), n, x - ox, y - oy)
        elif tipo == "s": c.ev(t, "up", s.serie(), s.ms(), n)
        else: c.ev(t, "cancel"); s.dita = {}; c.svuota(); return True          # il gesto era per l'iPad: Chrome lo dimentichi, senza aprire niente
        c.ev(t, "frame"); c.svuota(); return True

    def scrivi(s, testo):
        if not s.fk or not s.campo: return False
        c = s.fk.c; o = c.primo("zwp_text_input_v3")
        if not o: return False
        for i in range(0, len(testo), 900): c.ev(o, "commit_string", testo[i:i + 900]); c.ev(o, "done", c.ti_serie)       # un messaggio di Wayland non supera i 4 KB
        c.svuota(); return True

    def tasto(s, cod, mod=0):                   # i codici di evdev
        if not s.fk: return False
        c = s.fk.c; o = c.primo("wl_keyboard")
        if not o: return False
        if mod: c.ev(o, "modifiers", s.serie(), mod, 0, 0, 0)
        c.ev(o, "key", s.serie(), s.ms(), cod, 1); c.ev(o, "key", s.serie(), s.ms(), cod, 0)
        if mod: c.ev(o, "modifiers", s.serie(), 0, 0, 0, 0)
        c.svuota(); return True

    def appunti(s, testo):                      # il testo copiato sull'iPad, da incollare in Chrome
        s.mio = testo; o, s.suo = s.suo, None
        if o and o[0] in s.clienti and o[0].ogg.get(o[1].id) is o[1]: o[0].ev(o[1], "cancelled"); o[0].svuota()       # quello che aveva copiato lui non vale piu'
        if s.fk: s._offri(s.fk.c); s.fk.c.svuota()
    def _offri(s, c):
        d = c.primo("wl_data_device")
        if not d or s.mio is None: return
        i = 0xff000000 + c.nuovi; c.nuovi += 1; o = c.ogg[i] = Ogg(i, "wl_data_offer", d.v); c.ev(d, "data_offer", o.id)         # i numeri degli oggetti fatti da noi vanno in fila, per ogni connessione
        for m in TESTI: c.ev(o, "offer", m)
        c.ev(d, "selection", o.id)

    def comando(s, nome): return nome in TASTI and s.tasto(*TASTI[nome])

    def ridimensiona(s, w, h):                  # l'iPad e' girato: Chrome ridispone la pagina da solo
        if (w, h) == (s.W, s.H): return
        pix.pixman_image_unref(s.img); s._foglio(w, h)
        for c in s.clienti:
            for o in [o for o in c.ogg.values() if o.i == "wl_output"]: c.ev(o, "mode", 3, w, h, 60000); c.ev(o, "done")
        for u in s.top: u.c.configura(u); s.topo and u.dentro and u.w and s.in_mezzo(u)
        for c in s.clienti: c.svuota()
        s.sporco = []; s.segna(0, 0, w, h)

    def in_mezzo(s, u):
        g = u.geo or (0, 0, u.w, u.h); xy = max(0, (s.W - g[2]) // 2), max(0, (s.H - g[3]) // 2)
        if xy != (u.x, u.y): s.via_da_schermo(u); u.x, u.y = xy
    def chiudi_ultima(s):                       # come toccare la X della finestra davanti
        if s.top: u = s.top[-1]; u.c.ev(u.xt, "close"); u.c.svuota()

    def spegni(s):
        for c in list(s.clienti): c.via()
        for f in list(s.lettori): os.close(f)
        s.lettori = {}; s.srv.close()
        try: os.unlink(s.via)
        except OSError: pass

    def ms(s): return int(time.monotonic() * 1000) & 0xffffffff
    def serie(s): s.ser += 1; return s.ser

    def fuoco(s, u):                            # a chi vanno testo e tasti
        u = u.radice()
        if u.ruolo == "menu" or u is s.fk: return
        if s.fk and s.fk.o.id in s.fk.c.ogg:
            c = s.fk.c; k, t = c.primo("wl_keyboard"), c.primo("zwp_text_input_v3")
            if k: c.ev(k, "leave", s.serie(), s.fk.o.id)
            if t: c.ev(t, "leave", s.fk.o.id)
            c.svuota()
        s.fk = u; c = u.c; k, t = c.primo("wl_keyboard"), c.primo("zwp_text_input_v3")
        if k: c.ev(k, "enter", s.serie(), u.o.id, b""); c.ev(k, "modifiers", s.serie(), 0, 0, 0, 0)
        if t: c.ev(t, "enter", u.o.id)
        s._offri(c); c.svuota(); s._titolo()

    def sfoca(s, u):                            # la finestra non c'e' piu': la tastiera torna a quella di prima
        if s.fk is not u: return
        s.fk = None; s._campo(None); r = [x for x in s.top if x is not u and x.mappata]
        if r: s.fuoco(r[-1])
    def pieno(s): return bool(s.top) and s.top[-1].pieno
    def _titolo(s):
        t = s.top[-1].titolo if s.top else ""
        if t != s.titolo: s.titolo = t; s.su_titolo(t)
    def _campo(s, c):
        if c != s.campo: s.campo = c; s.su_campo(c)
    def _copiato(s, fd):                        # il testo copiato in Chrome, che arriva da un tubo
        try: d = os.read(fd, 65536)
        except BlockingIOError: return
        except OSError: d = b""
        s.lettori[fd] += d
        if d and len(s.lettori[fd]) < 1 << 20: return
        t = bytes(s.lettori.pop(fd)); os.close(fd); s.su_copia(t.decode("utf-8", "replace"))

    def chiudi_pop(s):
        for u in reversed(s.pop): u.c.ev(u.xp, "popup_done"); u.c.svuota()

    # ---- la pila delle finestre
    def dove(s, u):                             # l'angolo in alto a sinistra della superficie
        if u.ruolo == "sotto":
            if not u.padre: return None, None
            x, y = s.dove(u.padre); return (None, None) if x is None else (x + u.x, y + u.y)
        if u.ruolo in ("finestra", "menu"): g = u.geo or (0, 0, 0, 0); return u.x - g[0], u.y - g[1]
        return None, None

    def segna(s, x, y, w, h):                   # questo pezzo e' cambiato: si rifa' e si ricorda
        x1, y1 = max(0, x), max(0, y); x2, y2 = min(s.W, x + w), min(s.H, y + h)
        if x2 <= x1 or y2 <= y1: return
        if y1 < 90: s.barra = time.monotonic()  # nelle schede o nella barra dell'indirizzo
        s.componi(x1, y1, x2 - x1, y2 - y1); s.sporco.append((x1, y1, x2 - x1, y2 - y1)); s.stat["danni"] += 1

    def via_da_schermo(s, u):
        if not u.mappata: return
        x, y = s.dove(u); u.mappata = False
        if x is not None: s.segna(x, y, u.w, u.h)

    def pila(s):
        def giu(u):
            yield u
            for f in u.figli: yield from giu(f)
        for r in s.top + s.pop: yield from giu(r)

    def componi(s, x, y, w, h):
        vuoto = True
        for u in s.pila():
            if not u.mappata or not u.img: continue
            ox, oy = s.dove(u)
            if ox is None: continue
            a, b = max(x, ox), max(y, oy); c, d = min(x + w, ox + u.w), min(y + h, oy + u.h)
            if c > a and d > b: pix.pixman_image_composite32(SOPRA, u.img, None, s.img, a - ox, b - oy, 0, 0, a, b, c - a, d - b); vuoto = False
        if vuoto:                               # non c'e' piu' niente: nero, non quello che c'era prima
            for j in range(y, y + h): i = (j * s.W + x) * 4; s.px[i:i + w * 4] = bytes(w * 4)

    def sotto(s, x, y):                         # chi c'e' in quel punto
        for u in reversed(list(s.pila())):
            if not u.mappata: continue
            ox, oy = s.dove(u)
            if ox is None: continue
            g = u.geo if u.ruolo != "sotto" and u.geo else (0, 0, u.w, u.h)
            if ox + g[0] <= x < ox + g[0] + g[2] and oy + g[1] <= y < oy + g[1] + g[3]: return u, ox, oy
        return None, 0, 0


class Cliente:
    """una connessione: i suoi oggetti e i suoi messaggi. S e' lo schermo, uno per tutti"""
    def __init__(s, S, k): s.S, s.k = S, k; s.ogg = {1: Ogg(1, "wl_display", 1)}; s.fd = collections.deque(); s.sup = {}; s.usc = []; s.ti = {}; s.ti_serie = s.nuovi = 0; s.buf = bytearray()
    def primo(s, i): return next((o for o in s.ogg.values() if o.i == i), None)

    def leggi(s):
        try: d, anc, _, _ = s.k.recvmsg(1 << 16, socket.CMSG_SPACE(28 * 4))
        except OSError: d, anc = b"", []
        for a, b, c in anc:
            if b == socket.SCM_RIGHTS: x = array.array("i"); x.frombytes(c[:len(c) // 4 * 4]); s.fd.extend(x)
        if not d: s.via(); return
        s.buf += d; i = 0
        while len(s.buf) - i >= 8:
            o, t = struct.unpack_from("<II", s.buf, i); n = t >> 16
            if n < 8: s.via(); return
            if len(s.buf) - i < n: break
            try: s.richiesta(o, t & 0xffff, bytes(s.buf[i + 8:i + n]))
            except Exception as e:              # una richiesta che non ci si aspettava non deve fermare tutto
                s.S.guasti.append(f"{s.ogg[o].i if o in s.ogg else o}.{t & 0xffff}: {e!r}")
                if s.S.reg: print("GUASTO", s.S.guasti[-1], file=s.S.reg, flush=True)
            i += n
        del s.buf[:i]; s.svuota()

    def via(s):
        if s not in s.S.clienti: return
        s.S.clienti.remove(s)
        for l in (s.S.top, s.S.pop):
            for u in [u for u in l if u.c is s]: l.remove(u)
        for n in [n for n, d in s.S.dita.items() if d[0].c is s]: del s.S.dita[n]
        if s.S.fk and s.S.fk.c is s: s.S.sfoca(s.S.fk)
        for u in s.sup.values():
            if u.img: pix.pixman_image_unref(u.img); u.img = None
        for f in s.fd: os.close(f)
        s.k.close(); s.S._titolo(); s.S.segna(0, 0, s.S.W, s.S.H)

    def richiesta(s, oid, op, d):
        o = s.ogg.get(oid)
        if not o: return
        nome, firma, nuovo = P[o.i][0][op]; a = []; i = 0
        for t in firma:
            if t == "i": a.append(struct.unpack_from("<i", d, i)[0]); i += 4
            elif t in "uo": a.append(struct.unpack_from("<I", d, i)[0]); i += 4
            elif t == "f": a.append(struct.unpack_from("<i", d, i)[0] / 256); i += 4
            elif t in "sa": n, = struct.unpack_from("<I", d, i); b = d[i + 4:i + 4 + n]; i += 4 + (n + 3 & ~3); a.append(b[:-1].decode("utf-8", "replace") if t == "s" else b)
            elif t == "h": a.append(s.fd.popleft())
            else:
                inter, v = nuovo, o.v
                if t == "N": n, = struct.unpack_from("<I", d, i); inter = d[i + 4:i + 3 + n].decode(); i += 4 + (n + 3 & ~3); v, = struct.unpack_from("<I", d, i); i += 4
                n, = struct.unpack_from("<I", d, i); i += 4; no = s.ogg[n] = Ogg(n, inter, v); a.append(no)
        if s.S.reg: print(f"{s.S.ms() % 1000000} {o.i}@{oid}.{nome}{[x.i + '@' + str(x.id) if isinstance(x, Ogg) else x for x in a]}", file=s.S.reg, flush=True)
        f = getattr(s, o.i + "_" + nome, None)
        if f: f(o, *a)
        elif nome not in ("destroy", "release"): s.S.ignorati[o.i + "." + nome] += 1
        if nome in ("destroy", "release") and o.id in s.ogg: s.libera(o.id)

    def libera(s, i):
        s.ogg.pop(i, None)
        if i < 0xff000000: s.ev(s.ogg[1], "delete_id", i)        # gli altri li abbiamo creati noi

    def ev(s, o, nome, *a, fd=None):
        k, firma = P[o.i][1][nome]; b = b""; a = list(a)
        for t in firma:
            if t == "h": continue
            x = a.pop(0)
            if t in "sa": x = x.encode() + b"\0" if t == "s" else x; b += struct.pack("<I", len(x)) + x + b"\0" * (-len(x) % 4)
            elif t == "f": b += struct.pack("<i", round(x * 256))
            else: b += struct.pack("<i" if t == "i" else "<I", x)
        m = struct.pack("<II", o.id, 8 + len(b) << 16 | k) + b
        if s.S.reg: print(f"{s.S.ms() % 1000000} <- {o.i}@{o.id}.{nome}", file=s.S.reg, flush=True)
        if fd is None: s.usc.append(m); return
        s.svuota()
        try: s.k.sendmsg([m], [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", [fd]))])
        except OSError: s.via()

    def svuota(s):
        if not s.usc: return
        d, s.usc = b"".join(s.usc), []
        try: s.k.sendall(d)
        except OSError: s.via()

    # -- registro e pezzi globali
    def wl_display_sync(s, o, cb): s.ev(cb, "done", s.S.serie()); s.libera(cb.id)
    def wl_display_get_registry(s, o, r):
        for n, (i, v) in enumerate(GLOBALI, 1): s.ev(r, "global", n, i, v)
    def wl_registry_bind(s, o, n, no):
        if no.i == "wl_shm": s.ev(no, "format", 0); s.ev(no, "format", 1)
        elif no.i == "wl_seat": s.ev(no, "capabilities", 2 | (1 if s.S.topo else 4)); s.ev(no, "name", "ipad")
        elif no.i == "wl_output":
            s.ev(no, "geometry", 0, 0, 197, 148, 0, "Apple", "iPad", 0); s.ev(no, "mode", 3, s.S.W, s.S.H, 60000); s.ev(no, "scale", 1)
            if no.v >= 4: s.ev(no, "name", "IPAD-1"); s.ev(no, "description", "iPad")
            s.ev(no, "done")

    # -- memoria condivisa
    def wl_shm_create_pool(s, o, no, fd, n): no.f = fd; no.m = mmap.mmap(fd, n, mmap.MAP_SHARED, mmap.PROT_READ | mmap.PROT_WRITE)
    def wl_shm_pool_resize(s, o, n): o.m = mmap.mmap(o.f, n, mmap.MAP_SHARED, mmap.PROT_READ | mmap.PROT_WRITE)
    def wl_shm_pool_destroy(s, o): os.close(o.f)
    def wl_shm_pool_create_buffer(s, o, no, off, w, h, st, fmt):
        no.w = no.h = 0; no.img = None
        if fmt not in (0, 1) or w < 1 or h < 1 or st < w * 4 or off < 0 or off + st * h > len(o.m): raise ValueError("buffer fuori misura")
        no.w, no.h, no.fmt = w, h, fmt; no.c = ctypes.c_char.from_buffer(o.m, off); no.img = pix.pixman_image_create_bits(XRGB if fmt else ARGB, w, h, ctypes.addressof(no.c), st)
    def wl_buffer_destroy(s, o):
        if o.img: pix.pixman_image_unref(o.img); o.img = None; del o.c
        for u in s.sup.values():
            if u.buf is o: u.buf = None; u.nuovo = False

    # -- superfici
    def wl_compositor_create_surface(s, o, no): s.sup[no.id] = no.u = Sup(no, s)
    def wl_surface_attach(s, o, b, x, y): o.u.buf = s.ogg.get(b); o.u.nuovo = True
    def wl_surface_damage(s, o, x, y, w, h): o.u.danni.append((x, y, w, h))
    wl_surface_damage_buffer = wl_surface_damage
    def wl_surface_frame(s, o, cb): o.u.cb.append(cb)
    def wl_surface_destroy(s, o):
        u = o.u; s.S.via_da_schermo(u); s.sup.pop(o.id, None)
        if u.padre and u in u.padre.figli: u.padre.figli.remove(u)
        for l in (s.S.top, s.S.pop):
            if u in l: l.remove(u)
        for n in [n for n, d in s.S.dita.items() if d[0] is u]: del s.S.dita[n]
        s.S.sfoca(u)
        if u.img: pix.pixman_image_unref(u.img); u.img = None

    def wl_surface_commit(s, o):
        u = o.u; S = s.S
        if u.nuovo:
            b = u.buf; u.nuovo = False
            if not b or not b.img: S.via_da_schermo(u); u.w = u.h = 0; u.mappata = False
            else:
                if (b.w, b.h) != (u.w, u.h) or u.mem is None:
                    S.via_da_schermo(u)
                    if u.img: pix.pixman_image_unref(u.img)
                    u.w, u.h = b.w, b.h; u.mem = ctypes.create_string_buffer(b.w * b.h * 4); u.img = pix.pixman_image_create_bits(ARGB, b.w, b.h, ctypes.addressof(u.mem), b.w * 4)
                if S.topo and u.ruolo == "finestra" and u.dentro:          # le finestrelle in mezzo allo schermo
                    S.in_mezzo(u)
                nuova = not u.mappata
                if nuova: u.mappata = True; u.danni = [(0, 0, b.w, b.h)]
                for x, y, w, h in u.danni:
                    x1, y1 = max(0, x), max(0, y); w, h = min(x + w, b.w) - x1, min(y + h, b.h) - y1
                    if w <= 0 or h <= 0: continue
                    pix.pixman_image_composite32(COPIA, b.img, None, u.img, x1, y1, 0, 0, x1, y1, w, h)
                    ox, oy = S.dove(u)
                    if ox is not None: S.segna(ox + x1, oy + y1, w, h)
                S.stat["commit"] += 1; s.ev(b, "release")
                if u.ruolo == "finestra" and (nuova or not S.fk): S.fuoco(u)            # una finestra che si apre prende la tastiera
        u.danni = []; u.pronti += u.cb; u.cb = []
        if u.ruolo in ("finestra", "menu") and not u.detto: u.detto = True; s.configura(u)

    # -- sotto-superfici
    def wl_subcompositor_get_subsurface(s, o, no, su, pa): u, p = s.ogg[su].u, s.ogg[pa].u; no.u = u; u.ruolo = "sotto"; u.padre = p; p.figli.append(u)
    def wl_subsurface_set_position(s, o, x, y):
        u = o.u
        if (x, y) == (u.x, u.y): return
        m = u.mappata; s.S.via_da_schermo(u); u.x, u.y = x, y; u.mappata = m; ox, oy = s.S.dove(u)
        if m and ox is not None: s.S.segna(ox, oy, u.w, u.h)
    def _riordina(s, o, altra, sopra):
        u = o.u; p = u.padre; a = s.ogg[altra].u if altra in s.ogg else None
        if not p or u not in p.figli: return
        p.figli.remove(u); i = p.figli.index(a) + (1 if sopra else 0) if a in p.figli else 0; p.figli.insert(i, u)
    def wl_subsurface_place_above(s, o, altra): s._riordina(o, altra, True)
    def wl_subsurface_place_below(s, o, altra): s._riordina(o, altra, False)
    def wl_subsurface_destroy(s, o):
        s.S.via_da_schermo(o.u)
        if o.u.padre and o.u in o.u.padre.figli: o.u.padre.figli.remove(o.u)
        o.u.padre = None

    # -- finestre e menu
    def xdg_wm_base_get_xdg_surface(s, o, no, su): no.u = s.ogg[su].u; no.u.xs = no
    def xdg_wm_base_create_positioner(s, o, no): no.p = {"dim": (1, 1), "anc": (0, 0, 1, 1), "a": 0, "g": 0, "off": (0, 0)}
    def xdg_positioner_set_size(s, o, w, h): o.p["dim"] = (w, h)
    def xdg_positioner_set_anchor_rect(s, o, x, y, w, h): o.p["anc"] = (x, y, w, h)
    def xdg_positioner_set_anchor(s, o, a): o.p["a"] = a
    def xdg_positioner_set_gravity(s, o, g): o.p["g"] = g
    def xdg_positioner_set_offset(s, o, x, y): o.p["off"] = (x, y)
    def xdg_surface_set_window_geometry(s, o, x, y, w, h): o.u.geo = (x, y, w, h)
    def xdg_surface_get_toplevel(s, o, no): u = no.u = o.u; u.ruolo = "finestra"; u.xt = no; s.S.top.append(u)
    def xdg_toplevel_set_title(s, o, t): o.u.titolo = t; s.S._titolo()
    def xdg_toplevel_set_parent(s, o, p): o.u.dentro = s.ogg[p].u if p in s.ogg else None
    def xdg_toplevel_set_fullscreen(s, o, _): o.u.pieno = True; s.configura(o.u); s.S.su_pieno(True)
    def xdg_toplevel_unset_fullscreen(s, o): o.u.pieno = False; s.configura(o.u); s.S.su_pieno(False)
    def xdg_toplevel_destroy(s, o):
        u = o.u; s.S.via_da_schermo(u)
        if u in s.S.top: s.S.top.remove(u)
        s.S.sfoca(u); s.S._titolo()
    def xdg_surface_get_popup(s, o, no, pa, po): u = no.u = o.u; u.ruolo = "menu"; u.xp = no; u.dentro = s.ogg[pa].u if pa in s.ogg else s.S.top[-1] if s.S.top else None; s.posa(u, s.ogg[po].p); s.S.pop.append(u)
    def xdg_popup_grab(s, o, sede, n): s.S.presi.add(o.u)
    def xdg_popup_reposition(s, o, po, tok): s.S.via_da_schermo(o.u); o.u.mappata = o.u.img is not None; s.posa(o.u, s.ogg[po].p); s.ev(o, "repositioned", tok); s.configura(o.u); x, y = s.S.dove(o.u); s.S.segna(x, y, o.u.w, o.u.h)
    def xdg_popup_destroy(s, o):
        s.S.via_da_schermo(o.u)
        s.S.presi.discard(o.u)
        if o.u in s.S.pop: s.S.pop.remove(o.u)

    def posa(s, u, p):                          # dove va un menu: il punto d'aggancio, da che parte si apre, e poi dentro lo schermo
        w, h = p["dim"]; ax, ay, aw, ah = p["anc"]; a, g = p["a"], p["g"]; sin, des, su, giu = {3, 5, 6}, {4, 7, 8}, {1, 5, 7}, {2, 6, 8}
        x = ax + (0 if a in sin else aw if a in des else aw / 2); y = ay + (0 if a in su else ah if a in giu else ah / 2)
        x -= w if g in sin else 0 if g in des else w / 2; y -= h if g in su else 0 if g in giu else h / 2
        pa = u.dentro; bx, by = (pa.x, pa.y) if pa else (0, 0); X = min(max(0, bx + x + p["off"][0]), max(0, s.S.W - w)); Y = by + y + p["off"][1]
        if Y + h > s.S.H and by + ay - h >= 0: Y = by + ay - h           # non ci sta sotto: si apre sopra
        u.x, u.y = int(X), int(min(max(0, Y), max(0, s.S.H - h))); u.dim = (w, h); u.rel = (u.x - bx, u.y - by)

    def configura(s, u):
        if u.ruolo == "menu": s.ev(u.xp, "configure", *u.rel, *u.dim)
        elif u.dentro: s.ev(u.xt, "configure", 0, 0, struct.pack("<I", 4))
        else: s.ev(u.xt, "configure", s.S.W, s.S.H, struct.pack("<II", 2 if u.pieno else 1, 4))
        s.ev(u.xs, "configure", s.S.serie())

    # -- tastiera e testo
    def wl_seat_get_keyboard(s, o, no):
        with tempfile.TemporaryFile() as f: d = KEYMAP.encode() + b"\0"; f.write(d); f.flush(); s.ev(no, "keymap", 1, len(d), fd=f.fileno())
        if no.v >= 4: s.ev(no, "repeat_info", 0, 500)
    def zwp_text_input_manager_v3_get_text_input(s, o, no, seat):
        s.ti = {}
        if s.S.fk and s.S.fk.c is s: s.ev(no, "enter", s.S.fk.o.id)
    def zwp_text_input_v3_enable(s, o): s.ti = {"attivo": True}
    def zwp_text_input_v3_disable(s, o): s.ti = {"attivo": False}
    def zwp_text_input_v3_set_content_type(s, o, h, p): s.ti["scopo"] = SCOPO[p] if p < len(SCOPO) else "normale"; s.ti["aiuti"] = h
    def zwp_text_input_v3_set_cursor_rectangle(s, o, x, y, w, h): s.ti["cursore"] = (x, y, w, h)
    def zwp_text_input_v3_commit(s, o):
        s.ti_serie += 1; a = s.ti.get("attivo")
        if a and not s.ti.get("chiesto"): s.ti["chiesto"] = True; s.ev(o, "done", s.ti_serie)       # cosi' Chrome dice subito dov'e' il cursore, senza aspettare la prima lettera
        s.S._campo({k: s.ti[k] for k in ("scopo", "aiuti", "cursore") if k in s.ti} if a else None)
    def zxdg_decoration_manager_v1_get_toplevel_decoration(s, o, no, t): s.ev(no, "configure", 2)

    # -- appunti
    def wl_data_offer_receive(s, o, m, fd):
        try: os.write(fd, (s.S.mio or "").encode())         # al massimo qualche KB: in un tubo ci sta
        except OSError: pass
        os.close(fd)
    def wl_data_source_offer(s, o, m): o.mime = getattr(o, "mime", []) + [m]
    def wl_data_device_start_drag(s, o, src, da, icona, ser):            # dito fermo su un collegamento o su un'immagine: Chrome vorrebbe trascinarli. Annullando subito fa comparire il menu
        if src in s.ogg: s.ev(s.ogg[src], "cancelled")
    def wl_data_device_set_selection(s, o, src, ser):
        if src not in s.ogg: return             # lascia i suoi: quelli dell'iPad, se ci sono, restano
        m = next((m for m in TESTI if m in getattr(s.ogg[src], "mime", [])), None); s.S.mio = None; s.S.suo = s, s.ogg[src]
        if not m or len(s.S.lettori) > 4: return
        r, w = os.pipe2(os.O_CLOEXEC | os.O_NONBLOCK); s.S.lettori[r] = bytearray(); s.ev(s.ogg[src], "send", m, fd=w); os.close(w)


# ---- JPEG
tj = _libreria("turbojpeg")
tj.tjInitCompress.restype = ctypes.c_void_p
tj.tjCompress2.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_ulong), ctypes.c_int, ctypes.c_int, ctypes.c_int]
PIENO, META = 0, 2                              # il colore: a ogni pixel (4:4:4), o uno ogni quattro (4:2:0)
class Jpeg:
    def __init__(s): s.h = tj.tjInitCompress(); s.b = ctypes.create_string_buffer(5 << 20); s.v = memoryview(s.b).cast("B")
    def __call__(s, S, x, y, w, h, q, colore):  # un pezzo dello schermo S
        p = ctypes.c_void_p(ctypes.addressof(s.b)); n = ctypes.c_ulong(len(s.b))
        if tj.tjCompress2(s.h, S.base + (y * S.W + x) * 4, w, S.W * 4, h, 3, ctypes.byref(p), ctypes.byref(n), colore, q, 1024): raise OSError("JPEG non riuscito")
        return bytes(s.v[:n.value])


def png(S, file):                               # una fotografia di quello che si vede, per le prove
    import zlib
    r = bytearray()
    for y in range(S.H): z = S.px[y * S.W * 4:(y + 1) * S.W * 4]; o = bytearray(S.W * 3); o[0::3], o[1::3], o[2::3] = z[2::4], z[1::4], z[0::4]; r += b"\0" + o
    f = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(file, "wb") as g: g.write(b"\x89PNG\r\n\x1a\n" + f(b"IHDR", struct.pack(">IIBBBBB", S.W, S.H, 8, 2, 0, 0, 0)) + f(b"IDAT", zlib.compress(bytes(r), 1)) + f(b"IEND", b""))
