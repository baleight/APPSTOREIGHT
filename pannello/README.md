# Pannello: il programma per il PC

Con l'app **Pannello** l'iPad sulla scrivania mostra lo stato del PC e lo comanda col tocco. L'app disegna soltanto: i dati e i comandi li mette
questo programma, che gira sul PC.

| Stato | Comandi | Claude Code |
|---|---|---|
| <img src="../immagini/pannello-stato.png" width="280" alt="Processore, memoria, rete, dischi, temperature e processi del PC"> | <img src="../immagini/pannello-comandi.png" width="280" alt="Volume, musica, spazi di lavoro, programmi e blocco del PC"> | <img src="../immagini/pannello-claude.png" width="280" alt="Le quote, le sessioni aperte e una richiesta di permesso con Nega e Consenti"> |

## Cominciare

Servono l'app Pannello, che si installa da AppStorEight, il **cavo USB** e un PC con **Linux** e Python 3.11 o più nuovo. Non c'è altro da installare.

```sh
python3 pannello/pannello.py            # prova: resta aperto finché non premi Ctrl+C
python3 pannello/pannello.py installa   # parte da solo quando entri nel PC (systemd); "togli" per tornare indietro
```

Apri il Pannello sull'iPad: le pagine compaiono da sole. Se il cavo si stacca o il programma si ferma, l'app lo dice e poi si ricollega.
Quando chiudi l'app o si spegne lo schermo, il programma smette di lavorare.

La pagina Comandi usa quello che trova: `wpctl` per il volume, i lettori che parlano MPRIS (browser, Spotify, VLC) per la musica, `niri` per gli spazi
di lavoro. Con altri ambienti quei riquadri restano vuoti; pulsanti e programmi funzionano lo stesso.

## Scegliere pagine e pulsanti

Sta tutto in `~/.config/pannello/pannello.toml`, che nasce la prima volta già riempito, con le spiegazioni in cima. Si può cambiare mentre il
programma gira: l'iPad segue subito. Se c'è un errore restano le pagine di prima, e `pannello.py controlla` dice dov'è.

```toml
[[pagina]]
nome = "Lavoro"
simbolo = "work"
riquadri = [
  { tipo = "pulsanti", titolo = "Progetto", posto = [0, 0, 8, 2], voci = [
    { nome = "Compila", simbolo = "build", comando = "make -C ~/progetto", avvisa = true },
    { nome = "Spegni il server", simbolo = "power_settings_new", comando = "systemctl --user stop server", conferma = true }
  ] },
  { tipo = "script", titolo = "Backup", comando = "tail -n 3 ~/backup.log", ogni = 60, posto = [8, 0, 4, 2] },
  { tipo = "avvisi", posto = [0, 2, 12, 2] },
]
```

- `posto` è `[colonna, riga, larghezza, altezza]` su una griglia di 12 per 6; `verticale`, se vuoi deciderlo tu, su una di 6 per 12.
- `conferma = true` chiede un secondo tocco. `avvisa = true` dice sull'iPad quando il comando ha finito, e se è riuscito; se va male subito lo dice comunque.
- `script` mostra quello che scrive un tuo programma, riletto ogni tanti secondi.
- `avvisi` raccoglie i messaggi dei tuoi script, che compaiono anche in basso: `python3 pannello/pannello.py avvisa Copia finita`
- `dischi` accetta `cartelle = ["/", "/dati"]` e `nomi = { "/dati" = "Archivio" }`.
- `sempre_acceso = true`, in cima al file, tiene acceso lo schermo finché il Pannello è aperto.

I nomi dei simboli sono in [`app/pannello/simboli.txt`](../app/pannello/simboli.txt).

## Claude Code

La terza pagina mostra le quote del tuo abbonamento, le sessioni aperte e i permessi che [Claude Code](https://code.claude.com) sta chiedendo: rispondi
con **Consenti** o **Nega**. Si collega così:

```sh
python3 pannello/pannello.py claude          # mostra la modifica a ~/.claude/settings.json, chiede e ne tiene una copia
python3 pannello/pannello.py claude togli    # come prima
```

- La domanda resta **anche sul PC**, e vale la prima risposta. Se l'iPad non c'è, o non rispondi, non cambia niente. Il programma non approva mai da solo.
- Per quello che si riconosce come innocuo (leggere, lavorare sui file del progetto coi programmi di tutti i giorni) basta un tocco. Per tutto il resto ne
  servono **due**, e si legge perché: cancella, pubblica, usa la rete, esegue uno script, esce dal progetto...
- Il testo si vede tutto e com'è, anche i caratteri che di solito non si vedono. Se è lungo si legge a pagine, e Consenti si accende in fondo.
- Le domande che vogliono una risposta scritta restano sul PC.
- Le quote arrivano dalla riga di stato di Claude Code, le sessioni da `claude agents --json`: sono le vie previste. Non si leggono né si mandano credenziali.

## Sicurezza

- Passa tutto dal cavo: è il PC a collegarsi all'iPad, solo dalla scheda di rete USB. Dal Wi-Fi l'app non risponde.
- L'iPad manda il **nome** di un pulsante, mai un comando. Quale comando gli corrisponde sta solo nel file sul PC.
- I programmi del PC possono entrare nell'iPad col telnet, e fingere un tocco. Per questo, mentre il telnet è in uso e per un minuto dopo, **Consenti** è
  spento. Per chiudere del tutto quella strada, sull'iPad vai in **Rete** e spegni «Accesso dal PC» (dal sistema 1.1; per aggiornare dal PC va riacceso).
- Se il PC lo usano altre persone è più prudente `consenti = false` nel riquadro `claude-permessi`: dall'iPad si può solo negare.

## Che cosa è stato provato

| | |
|---|---|
| Prove automatiche sul PC: pagine, comandi, permessi, cavo che si stacca, file sbagliati | provato |
| Su un iPad 1 da 64 GB collegato a un PC con niri, con tocchi simulati: le pagine coi dati veri, pulsanti da uno e da due tocchi, avvisi, Nega, schermo sempre acceso, rifiuto dal Wi-Fi | provato |
| Con Claude Code vero: Consenti, Nega, la risposta data sul PC, le quote | provato con l'interfaccia dell'iPad fatta girare sul PC |
| Consenti premuto col dito sull'iPad | **mai** |
| Altri ambienti grafici (GNOME, KDE) | **mai** |

L'idea viene da [PhoneBox](https://github.com/ersinkoc/phonebox) di Ersin Koç; il codice è scritto da capo, sotto GPL-2.0 o successiva.
