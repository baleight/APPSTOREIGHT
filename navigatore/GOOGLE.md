# L'account Google in Posta, Agenda e Contatti

È facoltativo: senza, le app funzionano come sempre. Serve il sistema **1.3** o più nuovo. Il PC serve solo per collegare l'account: dopo, l'iPad fa tutto
da solo col Wi-Fi.

| App | Che cosa ci trovi | Permesso chiesto a Google |
|---|---|---|
| Posta | Gmail, senza una password a parte | leggere, spedire e cancellare la posta (`https://mail.google.com/`) |
| Agenda | gli impegni di Google Calendar, accanto ai tuoi | solo leggere (`calendar.readonly`) |
| Contatti | i contatti di Google, anche in Posta e fra i compleanni di Agenda | solo leggere (`contacts.readonly`) |
| YouTube | le tue iscrizioni; spento in partenza, [qui sotto c'è il perché](#youtube-leggi-prima) | solo leggere (`youtube.readonly`) |

Si sceglie app per app, e si cambia idea quando si vuole.

## La prima volta, sul PC

Google vuole sapere quale programma chiede il permesso. Qui il programma sei tu: crei un progetto **personale**, che funziona solo col tuo account. È gratis
e si fa una volta sola.

1. Apri [la pagina dei progetti personali](https://console.cloud.google.com/auth/overview/personal?apis=ws&clientType=desktop) ed entra con **lo stesso
   account** che userai sull'iPad. Se non hai mai usato Google Cloud, prima ti chiede di accettare le sue condizioni.
2. Il tipo di applicazione dev'essere **App desktop** (*Desktop app*): di solito è già scelto. Non spuntare la voce sugli agenti AI. Accetta le condizioni e
   premi **Continua**.
3. Nella finestra che si apre premi **Scarica JSON**. Fallo subito: dopo averla chiusa il segreto non si vede più.
4. Quell'indirizzo chiede a Google di attivare anche i servizi. Controlla quelli che ti servono, con il progetto appena creato scelto in alto (di solito si
   chiama `personal-mode-app`): [Gmail](https://console.cloud.google.com/apis/library/gmail.googleapis.com),
   [Google Calendar](https://console.cloud.google.com/apis/library/calendar-json.googleapis.com),
   [People, cioè i contatti](https://console.cloud.google.com/apis/library/people.googleapis.com). Se in una pagina c'è **Abilita**, premilo.
5. Dai il file al Navigatore, poi cancellalo:

```sh
python3 navigatore/navigatore.py google ~/Scaricati/client_secret_....json
```

I nomi dei pulsanti sono quelli della [guida di Google](https://support.google.com/cloud/answer/15544987#personal-mode-onboarding) a dicembre 2026: possono
cambiare. Attivare un servizio nel tuo progetto non dà accesso a niente: quello che l'iPad può vedere lo scegli dopo, collegandolo.

## Collegare l'iPad

1. Attacca il cavo, con `navigatore.py` acceso sul PC.
2. Sull'iPad: **AppStorEight**, **Account**, **Nelle app dell'iPad**. Scegli le app e tocca **Collega**.
3. Si apre la pagina di Google nel Navigatore: entra e conferma. Lascia spuntate tutte le voci che ti servono.
4. La pagina torna da sola. Agenda e Contatti si riempiono in pochi secondi; in **Posta** tocca **Usa questo**.

Agenda si aggiorna ogni mezz'ora, Contatti ogni sei ore. Impegni e contatti di Google sull'iPad si leggono soltanto: si cambiano dal telefono. Gli impegni di
Google non suonano.

## YouTube: leggi prima

Le [regole di YouTube](https://developers.google.com/youtube/terms/developer-policies-guide) non ammettono che le sue API si usino insieme a programmi non
ufficiali, e l'app YouTube dell'iPad lo è. Fra le conseguenze possibili scrivono il ritiro del progetto e anche «termination of the Google account», la
chiusura dell'account. Per questo la voce è spenta, e l'iPad chiede conferma prima di accenderla. **Il consiglio è di lasciarla spenta.**

Le stesse iscrizioni si portano nell'app senza rischi e senza collegare niente:

1. Su <https://takeout.google.com> premi **Deseleziona tutto**, spunta **YouTube e YouTube Music**, e nei suoi dati lascia solo **iscrizioni**.
2. Crea l'esportazione. Google manda un'email con un file `.zip`: dentro c'è `iscrizioni.csv`.
3. Mandalo all'iPad col cavo, poi apri YouTube: le aggiunge da sola.

```sh
python3 foto/invia.py iscrizioni.csv
```

## Smettere

- **Un'app sola**: AppStorEight, Account, Nelle app dell'iPad, e spegni il suo interruttore. I dati scaricati spariscono subito, anche i messaggi della Posta.
- **Tutto**: nella stessa pagina, **Scollega**. L'iPad cancella permesso e dati, e lo dice a Google. Se in quel momento non c'è Internet te lo segnala: il
  permesso si toglie da <https://myaccount.google.com/connections>.
- **Sul PC**: `navigatore.py google togli` dimentica il client. Il progetto si elimina da Google Cloud.
- **iPad perso o venduto**: togli il permesso da <https://myaccount.google.com/connections>, anche senza l'iPad in mano.

## Sicurezza

- **La password** la vedono solo Chrome e Google. L'iPad riceve un permesso, che vale solo per le cose che hai scelto.
- **Il permesso sta solo sull'iPad**, in un file che leggono soltanto i programmi di sistema. Non è cifrato: chi ha l'iPad in mano, un PC e il cavo può
  leggerlo. Metti un codice allo schermo, in Sistema, e spegni **Accesso dal PC**, in Rete.
- **Sul PC** restano il nome e il segreto del client, in `~/.config/navigatore/google.json`, leggibili dal tuo utente. Da soli non aprono niente.
- **Le app** non vedono il permesso. La Posta riceve un gettone che vale un'ora, solo per la posta. Il programma che parla con Google gira in una gabbia sua, che
  non vede i tuoi documenti.
- **Nessun altro** riceve i tuoi dati: l'iPad parla direttamente con Google.

## Senza un progetto

- **Gmail**: Posta funziona anche con una [password per le app](https://myaccount.google.com/apppasswords); serve la verifica in due passaggi.
- **Contatti**: da <https://contacts.google.com> esporta un file vCard (`.vcf`) e aprilo sull'iPad da File.
- **Agenda**: un file `.ics` esportato da Google Calendar si apre da File, e gli impegni diventano tuoi: da lì in poi non si aggiornano.

## Se qualcosa non va

| Che cosa vedi | Che cosa fare |
|---|---|
| «Manca un passo sul PC» | il client non c'è: rifai il passo 5 |
| `client_user_mismatch` nella pagina di Google | sei entrato con un account diverso da quello del progetto |
| «Nel tuo progetto Google questa API è spenta» | manca il passo 4 per quell'app; dopo averlo attivato aspetta qualche minuto |
| «Google non accetta più il permesso» | l'hai tolto, hai cambiato password, o l'account è protetto dal programma di protezione avanzata: tocca **Collega di nuovo** |
| Un account di scuola o di lavoro non si collega | decide chi lo amministra |
| La pagina di Google rifiuta la posta («app bloccata» o `invalid_scope`) | spegni Posta e collega il resto; per Gmail usa una password per le app, [qui sopra](#senza-un-progetto) |

## Che cosa è stato provato

Sul PC e sull'iPad, sempre con un Google **finto** fatto sulle forme dei documenti ufficiali: permesso dato e negato, scaduto, tolto, servizi spenti, rete che
manca. **Mai provato con un account vero.** Le prove sono in `sorgenti/test/`, nel repository del sistema: `test_google.py`, `test_google_app.py`, `test_google_rete.py`, `test_navigatore_pc.py`.
