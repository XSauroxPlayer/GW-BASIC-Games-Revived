# GW-BASIC Games Revived

[English](README.md)

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

Undici giochi in BASIC per i primi PC IBM, ritrovati insieme su un vecchio floppy, su Windows 10 e 11. Un solo piccolo
programma legge ed esegue i file `.BAS` originali: un interprete GW-BASIC scritto apposta, con lo schermo CGA,
l'altoparlante e la velocità di un PC IBM a 4,77 MHz. Niente DOS, niente emulatore, niente da installare.

![L'elenco, Hopper, Donkey e Breakout](docs/screenshot.png)

| Gioco | |
| --- | --- |
| 747 IFR Flight Simulator | decollo, crociera e atterraggio con i soli strumenti (dalla rivista BYTE) |
| Artillery | due batterie di cannoni ai lati di una montagna, due giocatori |
| Blackjack | contro il banco, con raddoppio, divisione e assicurazione |
| Breakout | mattoni in modo testo, con muri che possono avvicinarsi |
| Donkey | il gioco di guida che accompagnava il PC IBM |
| Hopper | attraversa la strada e il fiume |
| Othello | contro il computer, cinque livelli (in italiano) |
| Pong-Pong | metti le racchette per mandare la palla sui bersagli |
| Snake | mangia, cresci, non toccarti; dieci schermi |
| Star Lanes | fonda e unisci compagnie di trasporto spaziale, 2-4 giocatori |
| Vampire's Castle | avventura testuale |

## Giocare

1. Scarica `GW-BASIC-Games-Revived.zip` dalle [release](../../releases) ed estrailo dove vuoi.
2. Avvia `BasicGames.exe`, scegli un gioco con le frecce e premi Invio. L'elenco mostra le regole e i tasti di ogni
   gioco, in italiano o in inglese.

| Tasto | Azione |
| --- | --- |
| F12 | dal gioco torna all'elenco |
| F11 / Alt+Invio | schermo intero |
| L, S, V | nell'elenco: lingua, velocità, volume |
| Esc | nell'elenco: esce |

Dentro i giochi il Blocco maiuscole è sempre attivo, perché alcuni conoscono solo le lettere maiuscole. Hopper si gioca
con la tastiera: rispondi K alla prima domanda. Un volo intero in 747 è spiegato passo per passo in
[docs/README-Revived.txt](docs/README-Revived.txt).

## Cosa fa

- Esegue i programmi originali, non dei rifacimenti: l'interprete è stato confrontato con il GW-BASIC 2.0 originale su
  numeri, numeri casuali, stampa, grafica, musica e tempo impiegato da ogni istruzione.
- Ripara ciò che le copie sul floppy avevano perso: cornici e simboli in Blackjack e Pong-Pong, una parola in Vampire's
  Castle, il nome di una tabella in Artillery che GW-BASIC rifiuta.
- Rende giocabile il 747: il listato era stato ricopiato dalla rivista e mancavano tre righe, perciò la velocità restava
  a 0 e nessun decollo poteva riuscire. Sono ricostruite, non prese dalla rivista.
- Othello propone un'altra partita anche quando vinci; prima rispondeva "MOSSA ERRATA".
- Le frecce funzionano anche in 747, Breakout e Pong-Pong, accanto ai tasti originali.
- Immagine nitida a ogni dimensione, 4:3, schermo intero senza cambiare risoluzione. Tutto resta nella cartella del
  gioco.

## Impostazioni

`BasicGames.ini`, scritto accanto all'exe:

| Chiave | Valori |
| --- | --- |
| `Language` | `auto`, `en`, `it` (l'elenco; i giochi restano nella loro lingua) |
| `Speed` | `100` = PC IBM, `200` il doppio |
| `Volume` | `0`-`100` |
| `Fullscreen` | `0` o `1` |

Hopper tiene i punteggi migliori in `games\HOPPER.SCO`.

## Compilare

Servono Visual Studio 2022 (compilatore C e CMake) e Python 3; nessun'altra libreria. Metti gli undici file `.BAS`
originali in `original/`, poi:

```
build.bat
```

crea `port/build/Release/BasicGames.exe` e la cartella di gioco `game/`, con i programmi riparati
(`tools/repair_games.py`). `tools/make_dist.ps1` crea `dist/GW-BASIC-Games-Revived.zip`.

Come funziona l'interprete, i tempi e tutte le riparazioni: [NOTES.md](NOTES.md) (in inglese).

## Prove

Serve Python con Pillow.

- `python tools/run_game.py HOPPER 30 5 "2:K"` gioca senza finestra, con un orologio virtuale e i tasti indicati, e
  lascia le schermate in `scratch/run/HOPPER/sheet.png`.
- `python tools/window_test.py` prova la finestra vera su un desktop nascosto: tasti, ridimensionamento, schermo intero,
  uso della CPU, chiusura.
- `python tools/run_dosbox.py` esegue un programma con il GWBASIC.EXE originale (non incluso) in DOSBox Staging.

## Licenza

L'interprete e gli strumenti: MIT, vedi [LICENSE](LICENSE). I giochi e i loro dati appartengono ai rispettivi titolari
dei diritti. Il font CGA viene dall'[Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) di VileR,
CC BY-SA 4.0 ([docs/FONT-LICENSE.txt](docs/FONT-LICENSE.txt)).

## Supporto

Se ti piace questo port, puoi sostenere il mio lavoro su [Ko-fi](https://ko-fi.com/xsauroxplayer).
