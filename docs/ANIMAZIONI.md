# Animazioni di Pepita - elenco e specifiche

Generato da `animations/catalog.json` con `python3 tools/anim_gallery/pack.py`.

Stato: **pronta** = nello zip e nel firmware galleria; **da creare** = segnaposto nella galleria.
Priorità: 1 = serve subito (Home, cure base, trucchi principali), 2 = poi, 3 = extra.

## Specifiche comuni (per ogni zip)

- Frame 256×256 px, PNG RGBA, sfondo trasparente vero.
- Linea di terra fissa: le zampe appoggiate stanno a y = 224 px in ogni frame.
- Stessa Pepita di 'corri': Cavalier King Charles bianco e castano, orecchie lunghe e mosse, collare rosso, medaglietta dorata a cuore.
- Stessa scala per tutte le animazioni: Pepita seduta alta circa 200 px, in corsa circa 230 px di larghezza.
- Camera ferma e NON ricentrare ogni frame: le zampe a terra stanno sempre sulla riga y = 224; tra un frame e l'altro si muove solo lei.
- Il primo e l'ultimo frame dei loop devono raccordarsi; le one-shot partono dalla posa di 'Respira' quando sono da seduta.
- Niente effetti disegnati nel frame (cuori, zZ, punti esclamativi, scintille, ombre a terra): li aggiunge il firmware. Gli oggetti di scena sì (ciotola, vasca, pallina, cuscino, frisbee).
- Stesso contenuto dello zip di 'corri': individual/pepita_<id>_01.png..., spritesheets/, assets_manifest.json.

## Elenco

| # | id (nome file) | Animazione | Gruppo | Priorità | Frame | fps | Tipo | Vista | Cosa succede | Stato |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | `corri` | Corri | Movimento | 1 | 8 | 10 | loop | di lato, verso destra | Corsa al galoppo, orecchie e coda al vento, lingua fuori. | **pronta** |
| 2 | `respira` | Respira | Base | 1 | 8 | 6 | loop | 3/4 frontale, seduta | Seduta tranquilla sul posto: il petto si alza e si abbassa, piccolo movimento delle orecchie. È la posa della Home. | **da creare** |
| 3 | `palpebre` | Sbatte le palpebre | Base | 1 | 6 | 12 | una volta | 3/4 frontale, seduta | Stessa posa e stessa posizione di 'Respira' frame 1: chiude e riapre gli occhi (aperti, socchiusi, chiusi, chiusi, socchiusi, aperti). | **da creare** |
| 4 | `scodinzola` | Scodinzola | Base | 1 | 8 | 10 | loop | 3/4 frontale, seduta | Seduta, coda che va a destra e sinistra, testa leggermente inclinata, espressione contenta. | **da creare** |
| 5 | `cammina` | Cammina | Movimento | 1 | 8 | 8 | loop | di lato, verso destra | Passo tranquillo, testa alta, coda alta che ondeggia. | **da creare** |
| 6 | `salta` | Salta | Movimento | 1 | 8 | 12 | una volta | di lato, verso destra | Rincorsa breve, stacco, volo con zampe raccolte, atterraggio. | **da creare** |
| 7 | `felice` | Felice | Emozioni | 1 | 8 | 10 | loop | 3/4 frontale | Saltella sul posto con le zampe anteriori, lingua fuori, occhi socchiusi dalla gioia. | **da creare** |
| 8 | `curiosa` | Curiosa | Emozioni | 1 | 6 | 8 | una volta | 3/4 frontale, seduta | Inclina la testa di lato e alza un orecchio, poi resta in posa (l'ultimo frame viene tenuto). | **da creare** |
| 9 | `allerta` | Allerta / Sorpresa | Emozioni | 2 | 6 | 12 | una volta | 3/4 frontale, seduta | Scatta con orecchie su e occhi grandi, corpo un po' indietro. | **da creare** |
| 10 | `triste` | Triste | Emozioni | 2 | 6 | 6 | loop | 3/4 frontale, sdraiata | Muso appoggiato sulle zampe, orecchie basse, sguardo verso l'alto, sospiro. | **da creare** |
| 11 | `affamata` | Affamata | Emozioni | 1 | 6 | 6 | loop | 3/4 frontale, seduta davanti alla ciotola vuota | Guarda la ciotola e poi la camera, si lecca il muso. | **da creare** |
| 12 | `sbadiglia` | Sbadiglia | Sonno | 2 | 8 | 10 | una volta | 3/4 frontale, seduta | Grande sbadiglio con occhi chiusi, poi si rilassa. | **da creare** |
| 13 | `addormenta` | Si addormenta | Sonno | 2 | 8 | 8 | una volta | 3/4 frontale | Da seduta si accuccia sul cuscino e chiude gli occhi (finisce nella posa di 'Dorme'). | **da creare** |
| 14 | `dorme` | Dorme | Sonno | 1 | 6 | 4 | loop | 3/4 frontale, acciambellata sul cuscino | Respiro lento e regolare, occhi chiusi, un orecchio che si muove appena. | **da creare** |
| 15 | `sveglia` | Si sveglia | Sonno | 2 | 8 | 10 | una volta | di lato | Si alza dal cuscino e fa lo stiracchiamento (zampe avanti, sedere in alto). | **da creare** |
| 16 | `malata` | Malata | Salute | 2 | 6 | 6 | loop | 3/4 frontale, sdraiata | Borsa del ghiaccio azzurra in testa, occhi stanchi, piccolo tremito. | **da creare** |
| 17 | `starnuto` | Starnuto | Salute | 3 | 6 | 12 | una volta | 3/4 frontale, seduta | Arriccia il naso, chiude gli occhi, starnutisce scuotendo la testa. | **da creare** |
| 18 | `brrr` | Ha freddo | Salute | 3 | 6 | 12 | loop | 3/4 frontale, seduta | Trema, orecchie basse, sciarpa rossa. | **da creare** |
| 19 | `mangia` | Mangia | Cura | 1 | 8 | 8 | loop | 3/4 frontale | Muso nella ciotola rosa con le crocchette, la testa si alza e si abbassa. | **da creare** |
| 20 | `beve` | Beve | Cura | 2 | 8 | 10 | loop | 3/4 frontale | Lecca l'acqua dalla ciotola azzurra. | **da creare** |
| 21 | `bagnetto` | Bagnetto | Cura | 1 | 8 | 8 | loop | 3/4 frontale, nella vasca | Nella vasca bianca con la schiuma, si muove un po' e sorride (bolle disegnate nella vasca, niente bolle volanti). | **da creare** |
| 22 | `scrolla` | Si scrolla l'acqua | Cura | 2 | 8 | 14 | una volta | 3/4 frontale, in piedi | Pelo bagnato, si scuote dalla testa alla coda. | **da creare** |
| 23 | `gratta` | Si gratta | Cura | 3 | 8 | 12 | loop | di lato, seduta | Si gratta dietro l'orecchio con la zampa posteriore. | **da creare** |
| 24 | `coccole` | Coccole | Cura | 2 | 6 | 6 | loop | 3/4 frontale, seduta | Occhi chiusi, testa inclinata come se ricevesse una carezza, espressione beata. | **da creare** |
| 25 | `veterinario` | Dal veterinario | Cura | 3 | 6 | 6 | loop | 3/4 frontale, seduta | Cerotto o benda, cuffietta da infermiera, sguardo un po' preoccupato poi sereno. | **da creare** |
| 26 | `pallina` | Gioca con la pallina | Gioco | 1 | 8 | 10 | loop | 3/4 frontale | Pallina da tennis gialla tra le zampe: la spinge e la rincorre sul posto. | **da creare** |
| 27 | `riporta` | Riporta la pallina | Gioco | 2 | 8 | 10 | loop | di lato, verso destra | Corre con la pallina in bocca. | **da creare** |
| 28 | `frisbee` | Prende il frisbee | Gioco | 2 | 10 | 12 | una volta | di lato, verso destra | Salto in alto e presa del frisbee rosa al volo, atterraggio. | **da creare** |
| 29 | `scava` | Scava | Gioco | 3 | 8 | 12 | loop | di lato | Scava una buca con le zampe anteriori, terra che vola. | **da creare** |
| 30 | `seduta` | Seduta | Trucchi | 1 | 6 | 10 | una volta | 3/4 frontale | Da in piedi si siede composta. | **da creare** |
| 31 | `zampa` | Dà la zampa | Trucchi | 1 | 6 | 8 | una volta | 3/4 frontale, seduta | Alza la zampa destra verso la camera e la tiene su (ultimo frame tenuto). | **da creare** |
| 32 | `rotola` | Rotola | Trucchi | 2 | 8 | 12 | una volta | di lato | Si sdraia e fa un giro completo sulla schiena. | **da creare** |
| 33 | `gira` | Gira su se stessa | Trucchi | 2 | 8 | 12 | una volta | vista dall'alto 3/4 | Gira un giro completo inseguendo la coda. | **da creare** |
| 34 | `morto` | Fa il morto | Trucchi | 2 | 8 | 10 | una volta | di lato | Si lascia cadere a pancia in su con le zampe in aria (ultimo frame tenuto). | **da creare** |
| 35 | `abbaia` | Abbaia | Trucchi | 1 | 6 | 12 | una volta | 3/4 frontale, seduta | Due 'bau' con la bocca aperta e la testa che scatta in avanti. | **da creare** |
| 36 | `balla` | Balla su due zampe | Trucchi | 3 | 8 | 10 | loop | 3/4 frontale | In piedi sulle zampe posteriori, zampe anteriori piegate, gira un po'. | **da creare** |
| 37 | `bentornato` | Bentornato | Eventi | 2 | 8 | 12 | una volta | frontale | Corre verso la camera scodinzolando e si ferma felice. | **da creare** |
| 38 | `regalo` | Apre un regalo | Eventi | 3 | 8 | 8 | una volta | 3/4 frontale | Pacco azzurro con fiocco rosa: tira il fiocco con i denti e il pacco si apre. | **da creare** |
| 39 | `festa` | Festa / Level up | Eventi | 2 | 8 | 12 | una volta | 3/4 frontale | Salto di gioia con cappellino da festa. | **da creare** |

## Come consegnarle

Uno zip per animazione, con la stessa struttura di quello di `corri`:

```
individual/pepita_<id>_01.png ... _NN.png
spritesheets/pepita_<id>_<colonne>x<righe>.png   (facoltativo)
assets_manifest.json   (action, frame_count, frame_size_px, suggested_fps, loop)
```

Io lo metto in `animations/<id>/`, porto lo stato a "pronta" nel catalogo, rigenero
`assets/gallery.bin` e la galleria la mostra al suo posto.
