# CavieBuddy 3.10 – recap di funzionalità e schermate

Questo documento descrive **ogni schermata** dell'orologio, cosa contiene, da
dove si apre, gli stati possibili e le interazioni. Tra parentesi quadre c'è il
nome dell'anteprima corrispondente in `tools/screen_preview/shots/` (la si
rigenera con `tools/screen_preview/build.sh`).

---

## Novità 3.10 – animazioni dall'asset pack (fase 1)

Pepita ora respira da ferma (idle, 4 frame) e corre davvero (6 frame) nei giochi
e nelle scene di corsa, con i frame ritagliati dalle tavole dell'asset pack
(collare rosso e medaglietta). Gli altri stati usano ancora le pose dei mockup.
Dettagli in [ASSETS.md](ASSETS.md).

## Novità 3.9 – Pepita è quella dei mockup

Il cane disegnato dal firmware (il "peluche" procedurale) è stato sostituito
dalla Pepita delle immagini dei mockup, ritagliata da lì (ingrandimento ×3 e
rimozione dello sfondo, `tools/render_lab/`). Ogni stato, scena di cura,
trucco, accessorio e il Level Up usano la posa del mockup corrispondente,
nella stessa posizione; il firmware disegna sopra solo i segni (cuori, "?",
"!", zZ, bolle, termometro, guinzaglio...). Le altre schermate (Stato,
Memoria, quadrante, negozio, Stile, giochi) usano le stesse pose ridotte.

A Natale la Home mostra Pepita intera con il cappello di Babbo Natale preso
dal mockup "Evento" [167_m_natale, 76, 82]. Le pose sono statiche (niente
battito di ciglia), come richiesto.

Il firmware 3.9 cambia la tabella delle partizioni: va flashato via USB e al
primo avvio il diario e le statistiche (LittleFS) ripartono da zero.

## Novità 3.8 – tutte le schermate dai mockup

Le schermate del mockup "Tutte le schermate e le funzionalità" sono state
realizzate come immagini statiche, senza animazioni
([confronto](novita_3_8.jpg)).

**Stati e umori [127–133].** Pepita è nella stanza serale, con un segno per
ogni umore: cuore, "?", "!", nuvoletta con la ciotola, "z z Z", borsa del
ghiaccio e termometro.

**Scene di cura [134–140].** In alto c'è un titolo con un'icona, in basso un
pulsante rosa:
- *Dai da mangiare*;
- ▶ per *Gioca*;
- *Parti* per la passeggiata;
- *Lava Pepita*;
- *Visita* dal veterinario.

*Bentornato* e *Regalo* non hanno pulsante.

**Trucchi a voce [141–147].** Ogni trucco ha i suoi segni e in basso il
microfono rosa con il nome del trucco.

**Copertine nuove:**
- *Sala giochi* [148]: palla e osso, pulsante "Gioca". Seguono le carte dei
  giochi [149–150].
- *Negozio* [151]: negozietto, pulsante "Entra". Seguono gli articoli [152].

**Pagine e pannelli:**
- Pomodoro [153]: pomodoro grande e "Avvia".
- *Attività di oggi* [154]: caselle di spunta.
- *Progressi* [155]: pagina nuova, con livello, barra e punti esperienza.
- *Level Up!* [156]: con il nastro.
- *Meteo* [157]: il Duomo al tramonto.
- *Impostazioni* [158]: righe di vetro, interruttore viola.
- *Trucchi* [159]: pulsanti rotondi.
- *Relax* [160]: tramonto sul mare per "Respira con Pepita 4-7-8".
- *Parla con Pepita* [161]: microfono viola, forma d'onda, pulsante stop rosso.
- *Menu* [162–163]: sei pulsanti di vetro intorno a "Cura Pepita", su due
  pagine. A o uno scorrimento cambia pagina.
- *Stile* [164–166]: la prima carta è la griglia *Accessori*, poi Pepita in
  stanza con il nome e "Indossato".

**Barra di stato e pallini.** La barra mostra Wi-Fi e un orologio grande; la
batteria compare solo se è scarica o in carica. I pallini pagina sono bianco
(quello attivo) e grigio.

## Novità 3.7 – vita quotidiana dal mockup

Le pagine Stato, Agenda, Strumenti, Cronometro, Pomodoro e Memoria seguono il
mockup "Vita quotidiana" (dettagli nelle sezioni 3–7):
- fondo nero, titoli più grandi in alto con icone lucide a colori;
- testo antialias (carattere Inter) e forme con bordi morbidi;
- pallini pagina con quello attivo giallo (dalla 3.8 bianco e grigio).

## Novità 3.6 – la nuova Home

La prima schermata segue il mockup della Home.

- **Stanza accogliente:**
  - pareti prugna, una tenda scura e un parquet scuro;
  - a sinistra una pianta in controluce, una credenza e un pouf;
  - a destra una lampada da tavolo, calda di giorno e la sera, spenta di
    notte (al suo posto la luce blu della luna);
  - al centro un tappeto rotondo a righe rosse e crema.

  Non c'è più la finestra con il cielo.
- **Pepita grande** (scala 8 da adulta, 7 da giovane, 6 da cucciola), seduta
  sul tappeto con una morbida ombra sotto e la luce della lampada addosso.
- **In alto solo Wi-Fi e ora**, sotto il meteo compatto ("☀ 18°").
  - La batteria compare solo se è scarica (< 20 %) o in carica [120].
  - Nome, livello, cuori e pallini pagina non sono più sulla Home: nome e
    livello restano nella pagina *Stato*, i pallini nelle altre pagine.
- **Scene ridimensionate:**
  - vasca di porcellana con piedini dorati e schiuma;
  - ciotola sul tappeto accanto alle zampe;
  - corsa, rotolata e "fai il morto" appoggiate al tappeto;
  - la didascalia della scena è sotto il tappeto, così non copre le zampe;
  - nella conversazione Pepita è seduta sul tappeto sotto il fumetto.

## Novità 3.4 – grafica dai mockup

La versione 3.4 ridisegna l'interfaccia seguendo i mockup. Dove le sezioni qui
sotto descrivono la grafica 3.3 (sfondi neri, card piatte), vale ora questo:

- **Sfondo delle pagine:** vignettatura prugna scura con anelli tenui e un
  bordo lucido (`ui::pageBg`).
- **Titoli:** icona + testo bianco in alto (es. ⚙ Impostazioni, ⏱ Cronometro).
- **Componenti "vetro"** (`src/ui_kit.*`): card traslucide `#221B2C` con bordo
  `#483E58`, pulsanti a pillola rosa `#EC548C`, dischi con gradiente,
  interruttori, caselle di spunta, barre arrotondate.
- **Home:** una stanza dipinta (libreria, pianta, lampada, quadretto con la
  zampa, tappeto a righe, parquet) in tre versioni: giorno, sera con la
  lampada accesa, notte [01, 104, 04]. La finestra mostra il cielo reale
  (ora, sole/luna, nuvole, pioggia, neve, nebbia) [105]. Nome in serif con
  ombra. Durante la passeggiata e la scena "Passeggiata" lo sfondo è un parco
  autunnale [06, 100–101].
- **Scene di cura:** al posto del nome, un titolo con icona ("Mangia",
  "Gioca", "Bagnetto"...) e una pillola rosa con la didascalia [111].
- **Pagine ridisegnate:** Stato (ritratto a sinistra, barre a destra) [23],
  Agenda (riga di icone per le schede) [24–27], Strumenti (4 dischi con
  gradiente) [28], Cronometro (card dei giri + 3 pulsanti tondi: Giro, Azzera,
  play/pausa) [29], Pomodoro (anello rosa, pomodori della sessione, pulsanti
  laterali play/pausa e stop) [33, 112], Memoria (fatti in pillole) [34],
  Stile, notifiche (schermo attenuato dietro la card), Voce ("Parla con
  Pepita", disco del microfono e onda ai lati) [52], Sala giochi (riquadri con
  "Gioca!") [44], Negozio (prezzo e "Compra") [46–47], Attività di oggi
  (checklist) [48], Relax [69–74].
- **Nuove schermate:**
  - **Level Up!** [110]: raggi dal centro, titolo ad arco giallo, Pepita,
    nastro rosa "Lv.N", "Brava Pepita! Hai raggiunto il livello N!", "tocca per
    continuare". Dura 5 s o fino a un tocco/tasto.
  - **Meteo** [106–107]: ottava pagina (dopo Stile). Città, temperatura grande
    con l'icona, cielo e skyline con le finestre accese che cambiano con l'ora
    e il tempo, condizione, min/max e probabilità di pioggia.
  - **Impostazioni** [108] (menu): Audio (interruttore), Luminosità (bassa /
    media / alta, salvata), Wi-Fi (rete attuale; tocco = modalità
    configurazione), Lingua (IT / EN / IT+EN), Info (versione e IP).
  - **Trucchi** [109] (menu): 7 pulsanti (Seduta, Zampa, Rotola, Salta,
    Abbaia, Gira, Fai il morto) e il suggerimento "oppure tieni premuto A e
    dillo!".
- **Menu azioni** [37, 113]: 12 pulsanti (vedi §9).
- **Pallini pagina:** ora sono 8 (Home, Stato, Agenda, Strumenti, Pomodoro,
  Memoria, Stile, Meteo).

---

## Novità 3.5 – minigiochi dai mockup

- **Sfondi dipinti:**
  - prato estivo per Acchiappa la pallina, Corsa, Equilibrista e Frisbee;
  - giardino di notte per le Lucciole;
  - pista innevata per la Slitta;
  - prato a riquadri per Scava l'osso;
  - tavola di legno per il Labirinto.

  Gli altri giochi usano la pagina scura "vetro".
- **Interfaccia comune:**
  - in alto un chip con il cronometro e il tempo rimasto ("⏱ 00:30");
  - un arco colorato sul bordo che si consuma;
  - cuori per le vite;
  - chip traslucidi con punteggio, round e lanci.
- **Introduzione** [117, 118, 59, 95]:
  - lo sfondo del gioco attenuato;
  - l'icona in un disco di vetro;
  - nome in giallo e "Lv.N";
  - la spiegazione in un riquadro;
  - Pepita e il chip "🏆 Record N".
- **Risultato** [116]:
  - raggi, coriandoli e stelle;
  - il titolo ad arco "Bravo!" ("Ben fatto!", "Riprova!" con 0 punti);
  - Pepita felice e il punteggio;
  - "Nuovo record!";
  - una pillola dorata "⭐ +N XP" e il chip delle crocchette "+N";
  - in basso, "tocca per uscire".
- **Zampe in memoria:** ora le zampe sono in una griglia 2 × 2 (in alto
  rosa e blu, in basso verde e giallo).
- **Riflessi** [114, 115]: Pepita sbuca dal basso; la pallina compare con un
  alone e dei raggi.
- **Lancio rotante** [54]: Pepita a sinistra e un quadrante a destra, con la
  zona verde e la freccia gialla.

---

## 0. Basi comuni

### Display e area utile
- AMOLED **rotondo 466 × 466 px**, centro (233, 233). Gli angoli del quadrato
  non si vedono: tenere testi e pulsanti dentro un cerchio di raggio ≈ 215 px.
- Il nero è pixel spento: sfondi neri o blu notte molto scuri, colori pieni e
  luminosi solo per gli elementi importanti.
- Lingua: italiano, oppure inglese, oppure italiano con qualche parola inglese.
  Le lettere accentate sono disegnate correttamente.

### Palette (dal codice, `src/ui_style.h`)
| Nome | Colore | Uso |
|---|---|---|
| Bianco | `#FFFFFF` | testi principali |
| Dim | `#78708C` | testi secondari, suggerimenti |
| Faint | `#2D283A` | tracce di barre/anelli vuoti, pallini pagina |
| Card | `#261E3A` | card, pulsanti tondi, riquadri |
| Viola | `#9B6BFF` | accento principale, registrazione voce |
| Viola scuro | `#342656` | anelli/sfondi di gioco |
| Rosa | `#FF5C9A` | cuori, record, Pepita |
| Giallo | `#FFD23C` | titoli di sezione, monete, punteggi |
| Verde | `#45D26B` | conferme, "tocca per giocare", obiettivi |
| Blu | `#4AA8FF` | acqua, igiene, info |
| Rosso | `#F04646` | errori, ✗, veterinario |
| Arancio | `#FFA028` | promemoria, timer, negozio |
| Bolla | `#F6F0FF` / testo `#281C40` | fumetti di Pepita |

### Font
FreeSans 9 pt (piccolo), FreeSans Bold 9 / 12 / 18 / 24 pt (piccolo grassetto,
medio, grande, enorme). L'ora del quadrante usa il 24 pt ingrandito ×2.

### Componenti ricorrenti
- **Barra di stato** (solo Home), a y ≈ 58: icona Wi-Fi a sinistra dell'ora
  (tre archi, attenuata offline), ora al centro. La batteria compare a destra
  solo se è sotto il 20 % o in carica. Di notte compare una piccola luna a
  sinistra del Wi-Fi.
- **Meteo compatto**, sotto la barra (y ≈ 92): icona del cielo + temperatura
  ("☀ 14°").
- **Pallini pagina** in basso (y ≈ 430), quello attivo bianco. Nascosti sulla
  Home (v3.6).
- **Frecce carosello**: triangoli lilla a sinistra e a destra, a metà altezza
  (Sala giochi, Negozio, Relax, Stile).
- **Chip**: pillole arrotondate (Card con testo giallo o bianco), es. "Timer
  29:39", "Vol ●●", "1 min".
- **Anello timer** sul bordo (r 220–228): arco che si consuma in senso orario
  partendo dall'alto (giochi a tempo, Pomodoro, passeggiata).
- **Toast**: pillola scura centrata a y ≈ 354 con una riga bianca, per 2,5 s
  (es. "Audio disattivato", "Brrr! Asciutta!").
- **Coriandoli**: pioggia colorata a tutto schermo per 3,5 s quando sale di
  livello.

### Comandi fisici
- **A clic**: pagina successiva. **A tenuto**: parla (push-to-talk).
- **B clic**: menu azioni. **B tenuto**: muto / audio.
- **Power**: torna alla Home, chiude un pannello, esce da un gioco.
- **Touch**: swipe sinistra/destra cambia pagina, tocco sul cane per le coccole.
- Lo schermo si attenua dopo 45 s. Il primo tocco lo risveglia soltanto.
  Quando è attenuato compare il quadrante (se attivo).

---

## 1. Pepita (l'avatar) – stati da prevedere nei mockup

Pepita è una Cavalier King Charles realistica (pelo, orecchie mosse, occhi
lucidi), seduta su un cuscino o un tappeto rosa a righe. Taglia per stadio:
**Cucciolo** (Lv.1–4) 128 px, **Giovane** (Lv.5–9) 160 px, **Adulto/Campione**
(Lv.10+) 192 px. Il Campione (Lv.20) ha la corona.

- **Umori**: normale, felice (occhi a mezzaluna, lingua, scintille gialle,
  coda veloce), curiosa ("?" giallo), affamata (occhi tristi + nuvoletta col
  ciotolino), assonnata (palpebre a metà, "z"), allerta ("!"), malata
  (termometro, goccia di sudore, occhi tristi).
- **Animazioni**: battito di ciglia in 3 passi, coda, respiro, orecchie
  elastiche (si alzano nel salto, si allungano all'atterraggio), saltello al
  tocco.
- **Tic spontanei**: starnuto ("Etciù!"), si gratta, rincorre la coda,
  sbadiglio.
- **Scene di cura** (≈ 6 s dopo un'azione):
  - pappa (ciotola rossa davanti);
  - gioco (corre di profilo verso una pallina da tennis che rimbalza);
  - passeggiata (corre di profilo, alberi che scorrono, guinzaglio rosso);
  - bagnetto (vasca bianca con bolle e schiuma);
  - veterinario (croce rossa, poi cuoricini);
  - bentornato (salti e cuori);
  - regalo (pacchetto azzurro con stelline).
  [05–08, 16–18]
- **Trucchi a voce**: seduta, zampa (zampa alzata), rotola, salta, abbaia
  ("Bau!"), gira, fai il morto (pancia in su con stelline). [10–14]
- **Dorme**: acciambellata sul cuscino con "z Z" che salgono. [04]
- **Accessori**:
  - collare rosso;
  - papillon blu (Lv.5);
  - bandana verde (Lv.8);
  - berretto + occhiali da sole (Lv.12);
  - dal negozio: cappellino da festa, coroncina di fiori, sciarpa,
    impermeabile giallo (che indossa da sola quando piove). [19–22, 61–62]
- **Cappelli degli eventi**: Babbo Natale, strega, orecchie da coniglio,
  cappellino da festa.
- **v3.3**:
  - gira la testa verso l'inclinazione (parallasse);
  - si scrolla l'acqua ("Brrr!", gocce azzurre, orecchie che sbattono);
  - risponde al doppio tocco (occhi grandi, "Bau!", saltello). [96–99]

---

## 2. Home [01–22, 63–68, 76–81, 96–99, 104–105, 119–120]

Pagina 1 di 8. Dall'alto in basso:
1. **Stanza dipinta** (v3.6): pianta in controluce, credenza e pouf a
   sinistra, lampada su un tavolino a destra, parquet scuro, tappeto a righe
   al centro. La lampada è accesa di giorno e la sera, spenta di notte (luce
   blu della luna). Si sposta leggermente con l'inclinazione (parallasse).
   Senza avatar realistico (pixel art) resta il cielo animato [119].
2. Barra di stato (Wi-Fi + ora) e, sotto, il meteo compatto.
3. **Pepita** grande, seduta sul tappeto (piedi a y ≈ 388) con un'ombra
   morbida, e gli oggetti del negozio intorno (osso a destra).
4. Nessun nome, cuore o pallino: la parte bassa resta libera per la stanza.

**Varianti**:
- tramonto con Pepita affamata [03];
- notte con Pepita che dorme [04];
- pioggia con impermeabile [19], neve con sciarpa [20], autunno con cappellino
  [21], alba con coroncina [22];
- **Eventi stagionali** [76–81]:
  - Natale: albero con luci e stella;
  - Capodanno: fuochi d'artificio;
  - Halloween: zucca illuminata e pipistrelli;
  - Pasqua: uova colorate;
  - San Valentino: cuori che salgono;
  - compleanno: torta con candeline e coriandoli.
- **Parallasse (v3.3)**: il cielo e gli oggetti scivolano in senso opposto
  all'inclinazione, Pepita si sposta di poco e gira la testa. [96–97]

**Interazioni**:
- tocco sul cane → coccole (saltello + reazione);
- tocco in alto → "colpetto";
- doppio tocco sul vetro (v3.3) → la chiami: si gira e abbaia [99];
- scuoti entro 2 minuti dal bagnetto → si scrolla [98];
- culla l'orologio la sera → si addormenta con la ninna nanna; di giorno
  saltella contenta.

### 2a. Conversazione [09]
Si apre quando arriva una risposta di Pepita (o mentre "pensa").
- In alto, in grigio: "Tu: <quello che hai detto>" (2 righe al massimo).
- **Fumetto** grande bianco-lilla con il testo di Pepita (effetto macchina da
  scrivere), con la punta verso il cane.
- Pepita seduta sul tappeto sotto il fumetto, sotto una forma d'onda viola.
- Mentre attende: "Ci penso..." con tre puntini animati.

### 2b. Durante una scena
Un fumetto piccolo in alto (2 righe) con la frase di Pepita, la scena sotto.
[10]

---

## 3. Stato e bisogni [23, 121]
Pagina 2 (v3.7, dal mockup "Vita quotidiana"), su fondo nero:
- in alto il nome "Pepita" in serif con una zampa rosa;
- sotto il chip "Lv.5 Giovane" con bordo giallo ("Lv.5" giallo);
- a sinistra Pepita grande seduta, con un'ombra morbida;
- a destra 5 righe con icona lucida, etichetta, barra arrotondata e
  percentuale (rossa se bassa):
  - Felicità (faccina, verde);
  - Sazietà (ciotola, giallo);
  - Energia (fulmine, viola);
  - Igiene (goccia, blu);
  - Legame (cuore, rosa);
- una linea sottile, poi "320 / 500 XP" con la barra rosa, la moneta con la
  zampa e i croccantini, la fiammella e la serie in giorni ("5 gg").

## 4. Agenda [24–27, 122]
Pagina 3 (v3.7):
- titolo "Agenda" con il calendario rosa;
- 5 schede quadrate con icona ed etichetta: Note (blocco giallo), Spesa
  (carrello), Da fare (spunta), Promem. (campanella), Calend. (calendario).
  La scheda attiva è viola con il bordo chiaro; le frecce viola ai lati
  cambiano scheda;
- 4 righe-pillola scure, larghe quanto il cerchio permette, scorrimento con
  swipe su e giù;
- ogni riga ha un cerchio vuoto oppure un disco verde con la spunta; il testo
  delle voci fatte è grigio e barrato. Le note hanno il blocco giallo;
- **Promemoria**: "18:00 Chiamare Marco", "dom. 08:15 …";
- **Calendario**: a sinistra "oggi"/"dom." e l'ora, a destra il titolo;
- con più di 4 voci compare "1-4 / 7" in basso.

Tocca una voce per segnarla fatta (o leggere la nota), tienila premuta per
eliminarla.

**Nota aperta** (pannello): icona foglio gialla in alto, testo grande centrato
su più righe, "tocca per chiudere".

## 5. Strumenti [28–32, 123–124]
Pagina 4.
- **Griglia** (v3.7): titolo "Strumenti" con la chiave inglese e 4 grandi
  dischi in vetro colorato 2×2:
  - Cronometro (viola, cronometro lilla; pallino verde se sta andando);
  - Timer cucina (marrone, cappello da cuoco arancio; pallino arancio se un
    timer è attivo);
  - Acqua (blu, goccia);
  - Dadi (rosa, dado 3D).
- **Cronometro** (v3.7):
  - titolo "Cronometro" con l'icona rosa;
  - tempo grande "02:16.2";
  - un riquadro con gli ultimi 3 giri ("Giro 3 02:16.2"), il più recente
    evidenziato in viola;
  - tre pulsanti tondi: "Giro" (viola), "Azzera" (grigio) e ▶ verde (‖ rosso
    mentre corre).

  Tocca il titolo per tornare alla griglia.
- **Timer cucina**: 6 chip a due righe (1, 3, 5, 10, 15, 30 min). Sotto, fino a
  3 barre arancio con il conto alla rovescia "09:40" e una × per annullare.
  Al termine compare la notifica Timer.
- **Acqua di oggi**: goccia grande con "5/8", pulsanti "−1" (Card) e "+1"
  (blu), 8 quadratini come bicchieri, "un bicchiere = +1".
- **Dadi**: due dadi bianchi grandi, "Totale 7", chip "Passa alla moneta".
  Modalità moneta: Testa/Croce. **v3.3**: scuoti l'orologio per lanciare.

## 6. Pomodoro [33, 125]
Pagina 5 (v3.7):
- titolo con il pomodoro lucido;
- un grande anello: la parte rosa (verde in pausa) è il tempo che resta e
  parte da mezzogiorno, con le estremità arrotondate;
- al centro il portatile viola, "Concentrazione", il tempo "17:23" e
  "Sessione 2 di 4" con i numeri in rosa;
- sotto, i pomodorini: rossi per le sessioni fatte e quella in corso, grigi
  per quelle che mancano;
- ai lati due pulsanti tondi: ‖ (pausa/avvio) a sinistra e ■ (stop) a destra.

## 7. Memoria e personalità [34, 126]
Pagina 6 (v3.7):
- titolo con il cervello rosa e "Ricorda:" in giallo;
- a sinistra Pepita seduta su un ripiano, con due cuoricini;
- a destra fino a 4 fatti in pillole con un cuore. Un fatto lungo va su due
  righe ("Ama le passeggiate / al parco");
- una linea, poi "🐾 Carattere: curiosa e birichina" e "★ Trucchi fatti: 12".

## 8. Crescita e stile [35–36]
Pagina 7.
- Titolo, poi 4 mini-Pepita per gli stadi (quello attuale incorniciato).
- Pepita grande al centro con l'accessorio in prova, frecce ◀ ▶ per sceglierlo.
- Sotto: il nome dell'accessorio e lo stato:
  - "Tocca il cane per indossarlo";
  - "Si sblocca al Lv.N";
  - "Lo trovi nel negozio" (con lucchetto).

---

## 9. Menu azioni (B) [37, 75, 113]
Sfondo prugna (con le stelle di notte). 12 pulsanti tondi di vetro (r 35)
con il bordo colorato, su un anello di raggio 160, in senso orario dall'alto:

| # | Voce | Icona e colore |
|---|---|---|
| 1 | Pappa | ciotola, rosso |
| 2 | Gioco | pallina, giallo |
| 3 | Passeggiata | albero, verde |
| 4 | Bagnetto | vasca, blu |
| 5 | Trucchi | zampa, rosa |
| 6 | Sala giochi | gamepad, viola |
| 7 | Negozio | borsa, arancio |
| 8 | Attività | coppa, giallo |
| 9 | Veterinario | croce, rosso |
| 10 | Buongiorno | sole che sorge, arancio |
| 11 | Relax | luna, lilla |
| 12 | Impostazioni | ingranaggio, grigio |

La configurazione Wi-Fi si apre ora da *Impostazioni → Wi-Fi*.

Dalla 3.8 i pulsanti sono divisi su due pagine da sei:
- pagina 1 (come nel mockup): Bagnetto, Veterinario, Impostazioni, Relax,
  Sala giochi, Pappa;
- pagina 2: Gioco, Passeggiata, Trucchi, Negozio, Attività, Buongiorno.

A o uno scorrimento cambia pagina; B chiude il menu. Al centro ci sono la
zampa rosa e "Cura Pepita". Di notte giochi
e passeggiate rispondono con il toast "Shh... ora si dorme".

---

## 10. Notifiche (card sopra la schermata) [38–43]
Una card centrale (≈ 330 × 220, alta ≈ 282 con due pulsanti), che entra dal
basso. Bordo colorato per tipo, icona in alto, testo centrato su 1–3 righe:

| Tipo | Bordo e icona | Pulsanti |
|---|---|---|
| Domanda / desiderio ("Passeggiata?", "Pappa?", "Bagnetto?", "Veterinario?") | viola; icona del desiderio | ✓ verde / ✗ rosso |
| Promemoria ("Chiamare Marco") | arancio; campanella | ✓ verde / "+10'" arancio |
| Telefono ("WhatsApp: Giulia – …") | blu; telefono | "OK" |
| Timer finito | arancio; cronometro | "OK" |
| Evento del calendario ("09:30 Dentista") | verde; calendario | "OK" |
| Info (sfida completata, regalo…) | viola | "OK" |

Interazioni:
- B = sì, A = no, oppure tocco sui pulsanti;
- **v3.3**: scatto del polso = chiudi (solo le notifiche informative);
  rotazione del polso = rimanda il promemoria di 10 minuti.

## 11. Voce [52]
- **Registrazione**:
  - microfono bianco in un cerchio viola;
  - "Ti ascolto..." e "rilascia A per inviare";
  - forma d'onda viola che segue il volume;
  - arco viola sul bordo = tempo usato (massimo 6 s).
- **Attesa**: "Ci penso..." con i puntini.
- **Risposta lunga** → pannello **Risposta** [50]: stellina gialla, la tua
  domanda in grigio, una linea, la risposta in bianco su più righe, "tocca per
  chiudere".

## 12. Buongiorno (briefing) [49, 103]
- Sole che sorge arancio, "Buongiorno!", la data in grigio.
- Meteo del giorno ("☀ Sereno 6°/15° pioggia 10%").
- Fino a 3 impegni di oggi in verde.
- Riga gialla "Da fare: 2 Spesa: 3 Promemoria: 2".
- **v3.3**: riga verde "Ieri: 8120 passi – obiettivo!".
- In basso a sinistra Pepita piccola, a destra la sua frase di incoraggiamento
  (generata da Claude).

## 13. Quadrante (schermo attenuato) [51, 82, 102]
Sfondo nero, aggiornato una volta al secondo:
- la data in grigio, in rosa con " – Natale" nel giorno dell'evento;
- l'**ora enorme**;
- il meteo;
- il prossimo impegno di oggi (icona calendario verde);
- **v3.3**: "🐾 7350 passi" (zampa gialla se l'obiettivo è raggiunto);
- Pepita piccola (o che dorme di notte), la batteria in grigio;
- un pallino arancio in alto se c'è una notifica.

**v3.3**: alzare il polso o fare doppio tocco riaccende la UI completa.
A faccia in giù: schermo spento e muto (non disturbare).

---

## 14. Sala giochi (carosello) [44–45, 83–84]
- Titolo giallo "Sala giochi".
- Cerchio Card (r 78) con l'icona del gioco che ondeggia.
- Nome del gioco, poi "Record: N" (o "Nessun record ancora"), poi "Tocca per
  giocare" in verde.
- Se è bloccato: icona grigia con lucchetto e "Si sblocca al Lv.N".
- **v3.3**:
  - etichetta blu "inclina l'orologio" sui giochi di movimento ("versione
    touch" senza sensore);
  - *Pepita dice* senza sensore mostra "Sensore di movimento non trovato" /
    "serve il giroscopio".
- Frecce ◀ ▶ e 14 pallini in basso.

### Schermate comuni dei giochi
- **Intro** [59, 95]: icona del gioco in alto, nome in giallo, istruzioni su 3
  righe, Pepita al centro-basso, "Record: N". Dura 2,2 s o finisce al tocco.
- **Risultato**: "Fine!" in giallo, il punteggio grande ("12 palline!", "245
  ms", "8/10 centri", "6 biscotti!", "45 s"…), "Nuovo record!" in rosa, "+N ●"
  monete, Pepita felice che scodinzola, "tocca per uscire".

### I 14 giochi

| # | Gioco | Sblocco | Schermata durante il gioco |
|---|---|---|---|
| 1 | **Acchiappa la pallina** | Lv.1 | Palline da tennis che cadono, Pepita di profilo in basso segue il dito; numero grande in alto, anello giallo di 30 s, "+1" verde [53] |
| 2 | **Riflessi** | Lv.1 | "Round 1/3", "Aspetta..." / "Troppo presto!", poi la pallina e "ORA!"; in basso l'ultimo tempo in ms |
| 3 | **Lancio rotante** | Lv.2 | Anello grigio con una zona verde e l'osso; Pepita al centro, una freccia gialla che le gira intorno; "lanci 2/10", punteggio "1/2" [54] |
| 4 | **Zampe in memoria** | Lv.3 | 4 cerchi grandi (rosso su, blu destra, verde giù, giallo sinistra) con zampe; al centro il numero e "guarda" / "tocca a te" [55] |
| 5 | **Scava l'osso** | Lv.4 | Prato 5×5 di zolle; le buche scavate mostrano la distanza (rosso vicino → blu lontano); "Osso 1/3 scavi 3", "Punti" [56] |
| 6 | **Corsa nel parco** | Lv.6 | Vista laterale: cielo, alberi in parallasse, prato; Pepita corre a sinistra, pozzanghere, staccionate, ossi in aria; anello verde di 60 s; "tocca per saltare"; "Splash!" [57] |
| 7 | **Ritmo a quattro zampe** | Lv.8 | Anello viola; zampe rosa che volano dal centro verso l'anello; Pepita balla al centro; "combo N", "5/24"; scritte "Perfetto/Bene/x" [58] |
| 8 | **Labirinto dell'osso** (v3.3) | Lv.2 | Riquadro in legno con muri crema, buche nere, osso come traguardo, pallina da tennis; "Labirinto 1/3", "118 s", anello verde 120 s; "Osso trovato!" / "Buca! Si riparte" [85] |
| 9 | **Pepita equilibrista** (v3.3) | Lv.3 | Cielo, prato; Pepita in basso che si sposta con l'inclinazione; torre di biscotti, ossi e crocchette sul naso che si inclina; scie di vento; arco in alto verde/arancio/rosso per il pericolo; numero dei biscotti; "Crollata!" [86] |
| 10 | **Slitta sulla neve** (v3.3) | Lv.4 | Vista dall'alto su neve azzurrina; Pepita su slitta rossa in alto che scende verso di te, solchi dietro; abeti con neve, pupazzi di neve, crocchette, regali che salgono; pillola in basso con punti e 3 cuori; anello blu 45 s; "+1" / "+5" [87] |
| 11 | **Lancia il frisbee** (v3.3) | Lv.2 | Vista laterale; tacche a 10/20/30/40 m, zona verde con il centro giallo; "Lancio 1/5", "vento ±N m" con freccia. Mira: Pepita seduta col frisbee, "scatta il polso per lanciare!" o barra di potenza. Volo: frisbee in arco e Pepita che corre. Esito: "Al volo! +3", "Presa! +2", "Vicino! +1", "Fuori!" con i metri [88–90] |
| 12 | **Pepita dice** (v3.3) | Lv.5 | Punteggio in alto, 3 cuori (diventano ✗); fumetto grande: "Pepita dice:" in viola (assente nei tranelli), icona della mossa (freccia sinistra/destra/su, onde = scuoti, freccia circolare = ruota), testo "Inclina a sinistra"…, barra del tempo; Pepita in basso. Esito in cima al fumetto: "Bravo!", "Non l'ho detto!", "Troppo lento!", "Mossa sbagliata!"; tra un comando e l'altro "Torna dritto..." [91–92] |
| 13 | **Caccia alle lucciole** (v3.3) | Lv.1 | Cielo notturno a fasce, stelle che brillano, siepe scura in basso; lucciole verdi-gialle che si accendono e spengono, una dorata; retino (cerchio a rete con manico); punteggio, anello verde-lime 45 s [93] |
| 14 | **Mano ferma** (v3.3) | Lv.1 | Livella: disco verde scuro con croce, anello verde che si stringe (arancio vicino al bordo, rosso lampeggiante quando sei fuori), bolla azzurra; "13 s" in alto, "mano ferma..." in basso [94] |

---

## 15. Negozio [46–47]
- Titolo arancio "Negozio" e il saldo "● 280".
- Anteprima grande dell'oggetto (Pepita con l'accessorio, oppure l'oggetto di
  casa: cuccia, cuscino, tappeto, osso).
- Nome, prezzo "● 40".
- Azione in verde: "Tocca per comprare", "Indossalo da Stile",
  "Tocca per mettere/togliere".
- Frecce ◀ ▶ e pallini.
- Oggetti: cappellino da festa, coroncina di fiori, sciarpa, impermeabile;
  cuscino blu e rosa, tappeto, osso giocattolo, cuccia.

## 16. Attività di oggi (sfide) [48]
- Titolo giallo.
- 3 card con un cerchio (verde ✓ se fatta), il testo ("Detta una nota", "Gioca
  2 partite", "2 comandi a voce", **v3.3** "Cammina 4000 passi"), una barra e
  "0/2" (i passi in numero, es. "1200").
- In fondo: "Serie: N giorni" in arancio, "Ogni sfida +10, tutte e 3: bonus!".

## 17. Relax [69–74]
- Titolo lilla "Relax".
- Cerchio scuro (r ≈ 60) con la scena animata del suono:
  - **Pioggia**: nuvola e gocce, Pepita acciambellata;
  - **Onde del mare**: luna e onde blu;
  - **Rumore rosa**: cerchi concentrici;
  - **Camino**: fiamme;
  - **Ninna nanna**: luna e note;
  - **Respiro 4-7-8**: un cerchio viola che si gonfia e si sgonfia, con
    "Inspira / Trattieni / Espira" e i secondi.
- Nome del suono, "Tocca per fermare/ascoltare" (verde se suona).
- Chip "Timer 29:39" (giallo; off → 15 → 30 → 60) e "Vol ●●" (3 livelli).
- Frecce ◀ ▶ e 6 pallini.

## 18. Passeggiata reale (v3.3, solo con il sensore di movimento) [100–101]
- Anello sul bordo = passi di oggi verso l'obiettivo di 6000 (verde, giallo
  quando è raggiunto).
- "Passeggiata" in verde in alto.
- **Riquadro parco** (y 92–262): cielo blu, alberi che scorrono, prato.
  Pepita corre di profilo al guinzaglio rosso mentre cammini; quando sei fermo
  è seduta e scodinzola. All'inizio: "Cammina con me!".
- Numero dei passi enorme, "passi", poi "12:54 0.92 km".
- Pulsante verde a pillola "Fine" in basso (A e B non fanno nulla, per non
  chiuderla per sbaglio).
- Alla fine: toast "1284 passi insieme! +5", scena passeggiata in Home e
  commento di Claude. Sotto i 100 passi diventa una passeggiata virtuale.

## 19. Configurazione (punto di accesso) [60]
"Configurazione", un QR grande su riquadro bianco (rete Wi-Fi), il nome della
rete in giallo "CavieBuddy-3F2A", "Password: 40718263", "Inquadra il QR, poi
apri http://192.168.4.1".

## 20. Aggiornamento firmware (OTA)
Anello viola che si riempie (r 160–175), "Aggiornamento" e la percentuale al
centro.

## 21. Schermata di test
Barre colorate con "TEST" e i dati del display (4 s, comando seriale
`screen`).

---

## 21b. Pagine web (telefono/PC)
- **Configurazione** (captive portal, http://192.168.4.1), con questi campi:
  - reti Wi-Fi (v3.5.1: fino a 5, con scansione), ognuna con password e "rimuovi";
    l'orologio si collega alla più forte nei paraggi;
  - chiave Anthropic, chiave Deepgram, password admin;
  - nome del cucciolo, lingua, genere;
  - orari di nanna e sveglia, fuso orario;
  - promemoria ogni N minuti, durate del Pomodoro;
  - città del meteo, link iCal;
  - schermo a riposo (quadrante / solo luminosità ridotta);
  - aspetto di Pepita (realistica / pixel art);
  - eventi stagionali, il tuo compleanno.
- **Pannello** (http://caviebuddy.local, utente admin):
  - stato di Pepita, grafico "Andamento (ultimi giorni)" di felicità, fame,
    energia e igiene;
  - Agenda: aggiungi nota, spesa, da fare o promemoria, esporta il testo;
  - istruzioni per le notifiche dal telefono;
  - "Ricorda di te" (memorie, "Dimentica tutto"), il diario;
  - impostazioni, aggiornamento firmware (OTA).

---

## 22. Funzionalità (riepilogo)

**Animale domestico**
- Bisogni: felicità, sazietà, energia, igiene, più il legame. Calano col
  tempo, più lentamente di notte.
- Ciclo giorno/notte: dorme dalle 22:30 alle 7:00, sbadiglia prima di
  dormire, saluta al risveglio.
- Crescita: livelli e stadi (Cucciolo, Giovane, Adulto, Campione), accessori
  che si sbloccano, personalità di Claude diversa per stadio.
- Salute: si ammala dopo 2 ore di trascuratezza e chiede il veterinario.
- Legame: il bentornato dopo un'assenza, un regalo al giorno se il legame è
  alto.
- Desideri: diventano domande sì/no.

**Intelligenza**
- Claude risponde a ogni evento in JSON: frase, umore, variazioni dei
  bisogni, cosa ricordare, desiderio, risposta, azione.
- Un "cervello" offline risponde quando manca la rete.
- Memoria di 4 fatti su di te.
- Chat vocale con push-to-talk e trascrizione Deepgram.
- Domande rapide con risposta completa.

**Assistente**
- Note, lista della spesa, cose da fare, promemoria a voce (anche "tra 20
  minuti", "domani alle 8 e mezza").
- Calendario iCal.
- Notifiche dal telefono via HTTP.
- Buongiorno con meteo, impegni e passi di ieri.
- Pomodoro, promemoria di benessere (acqua, stretching, occhi, respiro).
- Strumenti: cronometro, timer da cucina, acqua, dadi e moneta.

**Gioco ed economia**
- 14 giochi.
- Crocchette d'oro, 3 sfide al giorno con serie e bonus, negozio con vestiti
  e arredi.

**Ambiente**
- Meteo reale (Open-Meteo), cielo che segue l'ora, stagioni.
- Eventi: Natale, Capodanno, San Valentino, Pasqua, Halloween, compleanno di
  Pepita e il tuo, con regalo di crocchette.

**Relax**
- 6 suoni generati sull'orologio, con timer e dissolvenza.

**Movimento (v3.3, con il giroscopio)**
- 7 giochi a inclinazione.
- Parallasse della Home.
- Gesti con Pepita:
  - scuotere dopo il bagno;
  - cullare la sera;
  - doppio tocco per chiamarla.
- Faccia in giù = non disturbare.
- Alza il polso per accendere lo schermo.
- Gesti rapidi:
  - scuotere sui dadi;
  - scatto del polso per chiudere;
  - rotazione del polso per rimandare di 10 minuti.
- Contapassi con obiettivo di 6000 e passeggiata reale.

---

## 23. Lista delle schermate da disegnare (checklist)

1. Home: giorno, tramonto, notte che dorme, pioggia, neve, eventi (6),
   parallasse
2. Home: scene di cura (6) e trucchi (7)
3. Home: conversazione / "Ci penso..."
4. Stato e bisogni
5. Agenda: Note, Spesa, Da fare, Promemoria, Calendario, nota aperta
6. Strumenti: griglia, Cronometro, Timer cucina, Acqua, Dadi, Moneta
7. Pomodoro (concentrazione / pausa)
8. Memoria e personalità
9. Crescita e stile (sbloccato / bloccato / da negozio)
10. Menu azioni
11. Notifiche (6 tipi)
12. Voce: ascolto, attesa, risposta
13. Buongiorno
14. Quadrante (normale, evento, passi)
15. Sala giochi (sbloccato, bloccato, gioco di movimento, senza sensore)
16. Intro gioco e risultato
17. 14 giochi in partita, con gli stati di esito di frisbee e *Pepita dice*
18. Negozio (accessorio / arredo)
19. Sfide di oggi
20. Relax (6 suoni, acceso/spento)
21. Passeggiata reale (in corsa / ferma / obiettivo raggiunto)
22. Configurazione (QR), aggiornamento OTA, toast, coriandoli del livello
23. Pagine web: configurazione e pannello
24. **v3.4** Level Up, Meteo, Impostazioni, Trucchi, titoli delle scene
25. **v3.5** 14 giochi con sfondi dipinti, introduzione e risultato "Bravo!"
