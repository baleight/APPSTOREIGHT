# Navigatore: il programma per il PC

Con questo programma l'app **Internet** apre i siti di oggi: usa Google Chrome, che gira sul PC e si usa dall'iPad con le dita. Un browser moderno non sta
nei 256 MB di memoria dell'iPad 1, quindi il lavoro pesante lo fa il PC: all'iPad arrivano le immagini della pagina e l'audio, al PC tornano tocchi
e tasti. Quando il PC non c'è, Internet usa da sola il browser dell'iPad. (Fino al sistema 1.4 il Navigatore era un'app a parte.)

## Cominciare

Servono l'app Navigatore, che si installa da AppStorEight, il **cavo USB** e un PC con **Linux** e:

- Google Chrome, o il Chromium del tuo sistema (non le versioni Snap o Flatpak)
- Python 3.10 o più nuovo, `bubblewrap`, `pixman` e `libjpeg-turbo` (la libreria `libturbojpeg`)
- per l'audio `pactl` e `parec`, nel pacchetto `pulseaudio-utils` o `libpulse`; senza funziona, ma muto

```sh
python3 navigatore/navigatore.py controlla   # dice se manca qualcosa
python3 navigatore/navigatore.py             # prova: resta aperto finché non premi Ctrl+C
python3 navigatore/navigatore.py installa    # parte da solo quando entri nel PC (systemd); "togli" per tornare indietro
```

Apri Internet sull'iPad: Chrome compare da solo. Se il cavo si stacca, le pagine restano aperte sul PC per dieci minuti e tornano com'erano.
Quando chiudi l'app, si chiude anche Chrome; le schede si ritrovano la volta dopo.

## Usarlo

- Un dito tocca e scorre, due dita ingrandiscono, il dito fermo fa quello che sul PC fa il tasto destro.
- La tastiera compare da sola dove si scrive. **A-** e **A+** cambiano la grandezza della pagina, **Pagina intera** toglie le barre.
- **Indietro** chiude prima menu e avvisi, poi torna alla pagina di prima; dalla prima pagina esce. Se il sito l'ha aperto un'altra app, si torna lì.
- La stella, la barra dei preferiti e le impostazioni sono quelle di Internet. Il motore di ricerca scelto lì vale anche per la barra di Chrome.
- Copia e Incolla valgono anche fra Chrome e le altre app.
- I file scaricati vanno sul PC, nella cartella `iPad` dentro Scaricati. Da lì si scelgono anche quelli da mandare a un sito.

## L'account Google

È facoltativo. In AppStorEight tocca **Account**, poi **Entra**: si apre la pagina di Google, e da lì in poi Gmail, YouTube, Drive, Calendar e gli altri
siti di Google ti riconoscono. La password la leggono solo Chrome e Google: all'iPad arriva l'immagine della pagina, e il programma del PC guarda solo
**se** c'è un accesso, mai i suoi dati.

**Agenda e Contatti** non usano questo accesso: per loro si dà a Google un permesso a parte, una volta sola, e poi il PC non serve più. I passi sono in
[GOOGLE.md](GOOGLE.md).

## La posta (Geary)

`posta.py`, qui accanto, fa la stessa cosa per l'app **Posta**: sul PC gira [Geary](https://wiki.gnome.org/Apps/Geary), sull'iPad si tocca. Vuole il sistema 1.5 e,
oltre a quello che serve qui sopra (Chrome no), i pacchetti `geary`, `gnome-keyring` e `dbus`.

```sh
python3 navigatore/posta.py controlla   # dice se manca qualcosa
python3 navigatore/posta.py             # prova: resta aperto finché non premi Ctrl+C
python3 navigatore/posta.py installa    # parte da solo quando entri nel PC; "togli" per tornare indietro
python3 navigatore/posta.py dimentica   # cancella account, password e messaggi scaricati; sul server restano
```

- **Le caselle**: quelle che si aprono con indirizzo e password (IMAP e SMTP). Per Gmail, Yahoo e iCloud ci vuole una «password per le app». Outlook e Hotmail
  di solito non vanno: vogliono un accesso che Geary, fuori da GNOME, non fa.
- **Password e messaggi** stanno in `~/.local/share/posta-ipad`, leggibili solo dal tuo utente, in un portachiavi a parte senza un'altra password sopra.
  Il portachiavi del PC, il tuo Geary e gli altri tuoi file, dal recinto, non si vedono.
- **Gli allegati** che apri vanno nella cartella `iPad` dentro Scaricati, e da lì si scelgono quelli da spedire. «Invia», in File e Foto sull'iPad, apre un messaggio con
  quel file già allegato.
- I collegamenti nei messaggi si aprono in Internet, sull'iPad.

## Sicurezza e dati personali

- **Il collegamento** passa solo dal cavo. È il PC che chiama l'iPad: sul PC non si apre nessuna porta. Dall'iPad si accettano solo tocchi, testo, tasti
  e indirizzi `http`.
- **Chrome è chiuso in un recinto** (`bubblewrap`): dei tuoi file vede solo la cartella degli scaricamenti dell'iPad. Ha un profilo suo: non tocca
  il Chrome che usi sul PC, e non ne vede password e accessi.
- **Sono spenti** estensioni, sincronizzazione, password salvate, posizione, microfono, videocamera, notifiche, stampa e strumenti di sviluppo. I siti
  non possono aprire i file del PC, il PC stesso o l'iPad.
- **Accessi, cookie e cronologia** stanno in `~/.local/share/navigatore`, leggibili solo dal tuo utente. `navigatore.py dimentica` li cancella.
- Chi ha in mano l'iPad col cavo attaccato usa Chrome con il tuo account: metti un codice allo schermo, in Sistema.
- Google e i siti che apri ricevono gli stessi dati che ricevono da un Chrome normale.

## Che cosa è stato provato

Sul PC, con prove automatiche e Chrome vero (`sorgenti/test/test_navigatore_pc.py`, nel repository del sistema) e con Geary vero e un server di posta finto (`test_posta_pc.py`). Su un iPad 1 da 64 GB, con tocchi
simulati: siti, schede, tastiera, menu, avvisi, scaricamenti, scelta di un file, copia e incolla, due dita, un video di YouTube. **Mai provati**: una casella di posta vera, l'accesso a un
account Google vero, l'audio a orecchio, le dita vere, e i PC con una distribuzione diversa da Arch.

## Come funziona

`consenso.py` chiede a Google il permesso per le altre app e lo passa all'iPad, senza tenerlo. `schermo.py` è un piccolo schermo Wayland che esiste solo per Chrome (o per Geary): raccoglie quello che disegna e gli passa tocchi e testo. `navigatore.py` manda all'iPad
i pezzi cambiati come JPEG, prima alla svelta e poi nitidi. Sull'iPad li riceve `nv.c`, dentro una gabbia che non vede i tuoi documenti; in cima a quel file è
scritto che cosa si dicono. L'app che si tocca è in `app/navigatore/`.
