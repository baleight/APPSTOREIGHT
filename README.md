# AppStorEight

Lo store di [Linux per iPad 1](https://github.com/baleight/PadEightOS): 23 app da aggiungere al sistema. L'iPad le scarica da qui.

| Tutte installate | Lo store | YouTube |
|---|---|---|
| <img src="immagini/home.png" width="280" alt="La Home con tutte le app installate"> | <img src="immagini/negozio.png" width="280" alt="L'elenco delle app, ognuna col bottone Installa"> | <img src="immagini/youtube.png" width="280" alt="I video consigliati, la ricerca e gli argomenti"> |
| **Navigatore**: i siti di oggi | **Cornice** | **Scacchi**, uno degli otto giochi |
| <img src="immagini/navigatore.png" width="280" alt="Google Chrome sull'iPad, con la pagina GitHub di questo progetto"> | <img src="immagini/cornice.png" width="280" alt="Una foto a tutto schermo, con l'ora e la data"> | <img src="immagini/scacchi.png" width="280" alt="Una partita a scacchi contro l'iPad"> |
| **Musica** | **Meteo** | **Agenda** |
| <img src="immagini/musica.png" width="280" alt="Il lettore di musica con l'elenco dei brani"> | <img src="immagini/meteo.png" width="280" alt="Il meteo di oggi e dei prossimi giorni"> | <img src="immagini/agenda.png" width="280" alt="Il calendario del mese"> |
| **SpotifEight**: YouTube Music | | |
| <img src="immagini/spotifeight.png" width="280" alt="Il brano in ascolto: copertina, comandi e coda"> | | |

I video e le foto di queste immagini sono disegni di prova.

## Installare le app

Sull'iPad, col Wi-Fi acceso: tocca **AppStorEight**, poi **Installa**. Dallo stesso posto si aggiornano e si tolgono. Le app restano anche dopo lo
spegnimento; togliendone una, i suoi documenti restano.

Senza Wi-Fi, col cavo e Linux acceso, dal PC: `python3 -I app/negozio.py installa .`

## Le app

| App | Che cosa fa | Che cosa le serve |
|---|---|---|
| Agenda | impegni, promemoria e compleanni; se vuoi, anche gli impegni di Google Calendar | |
| Calcolatrice | i conti di tutti i giorni | |
| Contatti | la rubrica; legge i file `.vcf` e, se vuoi, i contatti di Google | |
| Cornice | le tue foto a tutto schermo, una dopo l'altra; col cavo lo schermo resta sempre acceso | |
| Disegno | un foglio bianco e dieci colori | |
| Foto | guarda le immagini e sceglie lo sfondo | |
| Giochi | Memoria, Quindici, Campo minato, Quattro in fila, Scacchi, Sudoku, Solitario, 2048 | |
| Libri | testi, EPUB e PDF; i libri gratuiti di Project Gutenberg | Wi-Fi per scaricare i libri |
| Mappe | le carte di OpenStreetMap | Wi-Fi |
| Meteo | il tempo di oggi e dei prossimi giorni | Wi-Fi |
| Monitor | processore, memoria e programmi in funzione | |
| Musica | brani MP3, radio e podcast | brani dal PC, o Wi-Fi |
| Navigatore | Google Chrome, che gira sul PC e si usa dall'iPad: i siti di oggi, coi video e l'audio; se vuoi, il tuo account Google | il cavo e un PC con Linux: vedi [`navigatore/`](navigatore/) |
| Notizie | i titoli dei giornali e gli articoli, puliti | Wi-Fi |
| Pannello | sulla scrivania: lo stato del PC, i suoi comandi, le sessioni e i permessi di Claude Code | il cavo e un PC con Linux: vedi [`pannello/`](pannello/) |
| Posta | Geary, un programma di posta leggero che gira sul PC e si usa dall'iPad (IMAP e SMTP; Outlook e Hotmail di solito no) | il cavo e un PC con Linux: vedi [`navigatore/`](navigatore/#la-posta-geary) |
| SendEight | manda e riceve file e testi con chi ha [LocalSend](https://localsend.org) (iPhone, Android, Windows, Mac, Linux), cifrati e senza passare da Internet; di solito circa 30 MB per volta | Wi-Fi, la stessa rete |
| SpotifEight | la musica di YouTube Music: consigli, classifiche, ricerca, album e artisti, coda, radio e testi a tempo, anche a schermo spento; preferiti e playlist restano sull'iPad, senza account | Wi-Fi |
| Terminale | la riga di comando di Linux | |
| Video | i video copiati e convertiti dal PC | il PC, una volta |
| Wallpaper | più di mille immagini dai film dello Studio Ghibli, scaricate dal loro sito quando le guardi: scegli col dito la parte da vedere e quanto sfocarla; anche con le tue foto | l'app Foto; il Wi-Fi per le immagini dei film |
| Wiki | Wikipedia, dizionario e traduttore, in italiano | Wi-Fi |
| YouTube | cerca e guarda i video, anche solo audio e a schermo spento; iscrizioni, cronologia e video salvati restano sull'iPad, senza account | Wi-Fi |

**Che cosa è stato provato.** Tutte sono provate sul PC con prove automatiche e su un iPad 1 da 64 GB, SpotifEight compresa, quasi sempre con tocchi simulati. **Mai provati**: SendEight con un telefono, e l'invio dall'iPad (provati: ricevere sull'iPad, da un PC con LocalSend; il resto solo sul PC); Posta con una
casella vera (solo con un server di prova), l'account Google in qualunque app (solo con un Google finto) e l'audio di YouTube e del Navigatore ascoltato da una persona. Per le app che
usano il PC: [Pannello](pannello/README.md#che-cosa-è-stato-provato), [Navigatore](navigatore/README.md#che-cosa-è-stato-provato).

## Sicurezza

- **SendEight è l'unica app che apre una porta sul Wi-Fi** (la 53317): solo mentre è sullo schermo, con Ricevi acceso. Uscendo si chiude. Niente arriva senza il tuo Accetta, tranne i
  testi brevi, che si vedono e basta. Chi parla con la rete gira in una gabbia: non legge i tuoi file e non raggiunge gli altri servizi dell'iPad.
- **Che cosa si installa.** Il catalogo è firmato (Ed25519). L'iPad ha la chiave pubblica e accetta solo un catalogo firmato, mai uno più vecchio di quello
  che conosce, e solo pacchetti con l'impronta scritta lì dentro.
- **File e pagine che arrivano da fuori.** I programmi che li aprono (messaggi, foto, video, libri, musica, mappe) girano in una gabbia, con un utente loro
  e le sole chiamate al kernel che servono. Chi va su Internet vede solo la sua cartella; chi legge i tuoi file non può scrivere né usare la rete. Serve il
  sistema 1.2: con l'1.0 e l'1.1 le app funzionano lo stesso, ma senza gabbia.
- **L'app vera e propria**, quella che disegna e riceve i tocchi, gira invece con tutti i permessi del sistema: se ne modifichi una, leggi quello che installi.
- **I tuoi dati** restano sull'iPad. Le app parlano solo con i servizi che usano, elencati in [LICENZE.md](LICENZE.md#servizi-su-internet). Account, password
  e messaggi di Posta stanno sul PC.

## Scrivere un'app

Un'app è una cartella in `app/`, con almeno due file. Questi bastano:

`app/ciao/scheda.txt`, quello che si legge nello store:

```
nome Ciao
versione 1.0
simbolo waving_hand
breve Saluta
testo La spiegazione lunga, che si vede nella scheda. \n va a capo.
```

`app/ciao/ciao.c`:

```c
#include "ipadui.h"
enum { B_CIAO = B_APP, B_ANCORA };
enum { S_CIAO = S_APP };
static int volte;
static int azione(int id)
{
    if (id == B_CIAO) { go(S_CIAO); return 1; }
    if (id == B_ANCORA) { volte++; inval_all(); return 1; }
    return 0;
}
static void bottoni(void) { nav(B_ANCORA, 292, 160, ST_ACC, "Ancora"); }
static void disegna(void)
{
    char b[40]; snprintf(b, sizeof b, "Ciao! %d", volte);
    textc(&f_big, 0, H / 2, W, 40, b, C(ON_SURFACE));
}
APP = {APP_HEAD("ciao", "Ciao"), .home = B_CIAO, .ord = 300, .scr = {S_CIAO}, .hue = 9, .action = azione, .layout = bottoni, .draw = disegna};
```

- Che cosa può fare un'app è scritto in `desktop/app.h`, nei sorgenti del sistema: ogni voce di `struct app` ha la sua spiegazione. Quelle che non
  servono si lasciano fuori. Le funzioni per disegnare e scrivere sono le stesse che usa il sistema.
- **L'icona** è un simbolo di [Material Symbols](https://fonts.google.com/icons) su una tinta: la riga `simbolo` della scheda ne dice il nome, `desktop/genera.sh ciao`,
  nei sorgenti del sistema, lo disegna in `app/ciao/icona.h`. Con `#include "icona.h"` e `.sym = &ic_waving_hand` compare nella Home; senza, c'è l'iniziale del nome.
  `.hue` è la tinta, da 0 a 23.
- **I colori** si prendono per ruolo, come `C(ON_SURFACE)`: così l'app segue il tema scelto, chiaro o scuro. Ruoli, pezzi pronti e regole dei pulsanti sono nel
  [README dell'interfaccia](https://github.com/baleight/PadEightOS/blob/main/sorgenti/desktop/README.md).
- I bottoni si numerano da `B_APP`, le schermate da `S_APP`. Se la tua app deve convivere con altre nuove, parti da un numero lontano dalle loro.
- `motore.c`, se c'è, è la parte che va su Internet: gira nel processo del browser, che ha già curl e i certificati (`browser/app.h`).
- `programmi NOME` nella scheda aggiunge un programma a parte, come `foto/` o `musica/`; `dati CARTELLA` mette nel pacchetto i file di una cartella dell'app.
- `sistema 1.1` nella scheda dice da quale versione del sistema in poi l'app funziona: su un iPad più indietro lo store lo spiega, invece di installarla.
- Un'app che si blocca più volte viene fermata dal sistema, che per il resto continua a funzionare.

## Compilare e pubblicare

Servono i sorgenti del sistema: metti le due cartelle una accanto all'altra e prepara gli strumenti come dice il
[README dei sorgenti](https://github.com/baleight/PadEightOS/blob/main/sorgenti/README.md).

```sh
sh foto/build.sh && sh musica/build.sh && sh video/build.sh && sh cornice/build.sh && sh sendeight/build.sh && sh wallpaper/build.sh      # i programmi a parte
bash pdf/mupdf.sh && sh pdf/build.sh                              # quello per i PDF, con MuPDF
bash youtube/ffmpeg.sh && sh youtube/build.sh                     # quello per YouTube e SpotifEight, con FFmpeg
sh navigatore/build.sh                                            # e quello per il Navigatore
bash app/compila.sh /tmp/app                                      # tutte le app, o solo quelle indicate dopo la cartella
python3 -I app/negozio.py pubblica /tmp/app/app /tmp/app/icone .  # pacchetti, icone e catalogo firmato
```

Anche Linux si aggiorna da qui: `app/negozio.py sistema ../sistema NEGOZIO` mette nel catalogo quello compilato in `sistema/`, con le novità scritte in
`sorgenti/NOVITA`. Gli iPad con la 1.6 o una più nuova lo trovano da soli, purché il kernel sia lo stesso.

Una versione pubblicata non cambia più: per un aggiornamento alza `versione` in `scheda.txt` e scrivi in `novita` che cosa cambia.

Per uno store tuo servono una chiave tua (`negozio.py chiave FILE`, che scrive quella pubblica da mettere in `browser/chiave.h` del sistema) e
l'indirizzo in `etc/negozio.conf`.

## Licenze

Il codice è sotto GPL-2.0 o successiva, il programma per i PDF sotto AGPL-3.0: [LICENZE.md](LICENZE.md).

## In English

This is the app store of [Linux per iPad 1](https://github.com/baleight/PadEightOS), a Linux system for the first-generation iPad. The iPad downloads the apps from
this repository: open **AppStorEight** on it and tap **Installa**. The catalogue is signed, and the iPad refuses anything else. The apps are in Italian.

Highlights: a **YouTube** client that needs no PC and no account, a **photo frame**, and **Navigatore**, which shows the desktop Google Chrome of a Linux PC
on the iPad over the USB cable, with touch, keyboard and sound.
