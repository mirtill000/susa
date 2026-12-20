# CavieBuddy – asset grafici (v3.10, fase 1)

Questo documento descrive come gli asset del pacchetto "CavieBuddy 3.3 – Asset
Pack" entrano nel firmware, quali sono già integrati, quali mancano e come se ne
aggiungono di nuovi senza toccare il motore grafico.

Fonte di verità: [`assets_manifest.json`](../assets_manifest.json).

---

## 1. Analisi preliminare (architettura esistente)

| Aspetto | Stato nel firmware |
|---|---|
| Libreria grafica | **M5GFX / M5Unified** (LovyanGFX). Nessuna libreria nuova introdotta. |
| Rendering | Ogni frame UI viene composto in un `M5Canvas` 466×466 RGB565 in PSRAM e inviato al display con `pushSprite` (`UiRenderer::render`, ~30 fps; il quadrante si ridisegna 1 volta al secondo). |
| Trasparenza | Le primitive `aa::` scrivono nel buffer del canvas con alpha a 8 bit (`put(x, y, r, g, b, a)`), quindi gli sprite RGBA vengono fusi sullo sfondo (stanza, parco, nero AMOLED) senza aloni. |
| Immagini già presenti | `rnd::` (Pepita dei mockup, `assets/renders.bin`), `ic::` (atlante icone/oggetti, `assets/icons.png`), `backdrop::` (sfondi JPEG), `av::` (vecchio avatar procedurale, `assets/pepita.avp`, solo come riserva). |
| Formato scelto | Quello di `rnd::`, già nel firmware: **palette a 256 colori per sprite (RGBA nella palette) + indici compressi zlib**. Rispetto a RGB565+alpha (3 byte/px) occupa ~0,3 byte/px in flash e 1 byte/px in PSRAM quando decodificato, con alpha a 8 bit. |
| Memoria | Flash app 5 MB per slot (OTA): firmware 4,22 MB → **~1 MB libero** per altri asset. PSRAM 8 MB: il canvas usa 434 KB, la cache degli sprite al massimo 12 sprite decodificati (~0,6 MB). Nessuna microSD: tutto è incorporato nel firmware. |
| Caricamento | Gli asset restano in flash (mappata in memoria); un frame viene decompresso in PSRAM solo quando serve (cache LRU a 12 posti, buffer riusati: niente `malloc` a ogni frame). Le animazioni vengono decodificate tutte all'avvio dell'animazione (`prefetch`), non durante il loop. |

Limite noto: il renderer ridisegna l'intero canvas a ogni frame (architettura
esistente, ~30 fps). L'animatore espone `changed()` per saltare i frame
identici; il ridisegno parziale (dirty rect) è previsto in una fase successiva.

---

## 2. Cosa ho ricevuto

Sono arrivate **5 tavole JPEG 1536×1024** (le immagini del pacchetto), non la
cartella `assets/` con i ~454 PNG descritta sulle tavole. Gli sprite vengono
quindi **ritagliati dalle tavole**: ingrandimento ×3 (EDSR) e scontornatura
sul fondo scuro delle tavole. Gli originali sono conservati in
`assets_src/boards/`.

| File | Contenuto |
|---|---|
| `assets_src/boards/board_a.jpg` | Animazioni principali (Idle, Felice, Corsa, Salto, Mangia, Dorme), espressioni, accessori, oggetti, icone |
| `assets_src/boards/board_b.jpg` | pepita_actions (Idle, Blink, Felice, Curiosa, Abbaia, Sorpresa, Salta, Corre, Gioca, Si gratta, Starnutisce, Sbadiglia, Mangia, Beve, Bagnetto, Si scrolla, Dorme, Malata, Veterinario), outfit, oggetti, icone UI, elementi giochi, fx |
| `assets_src/boards/board_c.jpg` | Stati principali (Neutra, Felice, Curiosa, Assonnata, Abbaia, Salta, Corre), scene di cura, umori, accessori |
| `assets_src/boards/board_d.jpg` | Pose principali, Camminata/Corsa/Salto, sequenze di cura, sprite sheet di esempio |
| `assets_src/boards/board_e.jpg` | Stati, animazioni (ciglia, scodinzola, respiro...), trucchi, scene di cura, cappelli eventi |

---

## 3. Struttura

```
assets_manifest.json          elenco di tutti gli asset, stato, sorgente, fps, loop
assets_src/                   ORIGINALI (PNG RGBA), mai sovrascritti dal build
  boards/                     le 5 tavole ricevute
  pepita/<anim>/<anim>_<n>.png   un PNG RGBA per frame (ritaglio ×3)
  pepita/<anim>/frames.json      cella comune + posizione di ogni frame
  pepita/<anim>_sheet.png        spritesheet a griglia regolare (n × 1 celle)
  accessories/ items/ minigames/<gioco>/ ui/ effects/ backgrounds/   (fasi successive)
tools/asset_pipeline/
  extract.py                  tavola -> frame PNG RGBA + spritesheet
  build.py                    PNG -> assets/renders.bin (formato del firmware)
assets/renders.bin            pacchetto incorporato nel firmware
src/sprite_anim.{h,cpp}       SpriteAnimator
src/ui_aa.{h,cpp}             rnd:: (decodifica, cache PSRAM, disegno 1:1 e scalato)
```

---

## 4. Asset integrati (fase 1)

| Sprite | File originale | Dimensione | Posizione nella cella | PNG | In flash | In PSRAM (decodificato) |
|---|---|---|---|---|---|---|
| `idle.0` | pepita/idle/idle_0.png | 244×247 | (1, 0) | 88 KB | 27 KB | 58 KB |
| `idle.1` | pepita/idle/idle_1.png | 234×244 | (6, 3) | 85 KB | 27 KB | 55 KB |
| `idle.2` | pepita/idle/idle_2.png | 233×246 | (8, 2) | 84 KB | 27 KB | 55 KB |
| `idle.3` | pepita/idle/idle_3.png | 234×246 | (6, 1) | 85 KB | 27 KB | 56 KB |
| `run.0` | pepita/run/run_0.png | 257×187 | (1, 2) | 68 KB | 19 KB | 46 KB |
| `run.1` | pepita/run/run_1.png | 228×188 | (16, 0) | 57 KB | 16 KB | 41 KB |
| `run.2` | pepita/run/run_2.png | 238×164 | (10, 10) | 60 KB | 17 KB | 38 KB |
| `run.3` | pepita/run/run_3.png | 231×178 | (14, 6) | 61 KB | 17 KB | 40 KB |
| `run.4` | pepita/run/run_4.png | 232×162 | (14, 3) | 58 KB | 16 KB | 36 KB |
| `run.5` | pepita/run/run_5.png | 228×178 | (15, 8) | 58 KB | 17 KB | 39 KB |

Totale animazioni: **~215 KB in flash**; in PSRAM al massimo ~225 KB (idle) o
~240 KB (run) mentre sono in uso. `renders.bin` completo: 1046 KB (39 sprite,
2 animazioni).

### Mappatura spritesheet e frame

| Animazione | Tavola, riga | Spritesheet | Griglia | Cella | Frame | fps | Tipo |
|---|---|---|---|---|---|---|---|
| `idle` | board_a, "Idle (4 frame)" | pepita/idle_sheet.png (988×249) | 4×1 | 247×249 | 4 | 3 | loop |
| `run` | board_a, "Corsa (6 frame)" | pepita/run_sheet.png (1560×190) | 6×1 | 260×190 | 6 | 10 | loop |

La cella è comune a tutti i frame: il fondo della cella è la linea di terra (le
zampe) e il frame resta centrato sull'asse della cella, così l'animazione non
"balla". Il firmware ancora la cella per il centro del bordo inferiore.

### Dove si vedono

- **Idle:** Home (Pepita sul tappeto, stato normale) e ogni schermata che la
  mostra seduta e tranquilla (Stato, Memoria, quadrante, Stile...). A Natale resta
  la posa statica con il cappello, perché il cappello è adattato a quella posa.
- **Corsa:** tutti i punti in cui corre: *Acchiappa la pallina*, *Corri e salta*,
  frisbee e le altre scene in cui `pa::drawRun` la fa correre.

---

## 5. Animazioni e stati di Pepita

`anim::Pet` → animazione del manifest (`pepita.states`):

| Stato | Animazione | Stato asset | Cosa si vede finché manca |
|---|---|---|---|
| idle | `idle` | **pronta** | – |
| running | `run` | **pronta** | – |
| happy | `happy` | in attesa (board_a "Felice", riga già individuata) | render "felice" del mockup |
| curious | `curious` | in attesa (board_c, fondo chiaro) | render "curiosa" |
| eating | `eat` | in attesa (board_a "Mangia") | render "mangia" |
| sleeping | `sleep` | in attesa (board_a "Dorme") | render "stanca" |
| jumping | `jump` | in attesa (board_a "Salto", riga già individuata) | render "salta" |
| barking | `bark` | in attesa (board_c "Abbaia") | render "abbaia" |

Sulla Home l'animazione cambia in tempo reale con lo stato: `drawRenderScene`
chiama `petAnim_.play(stato)`; se l'animazione non è nel pacchetto torna al
render statico del mockup (il "placeholder"). Appena i frame di uno stato
vengono estratti, compaiono senza toccare il codice.

### API (`src/sprite_anim.h`)

```cpp
anim::SpriteAnimator a;
a.play("idle", now);          // o a.play(anim::Pet::Running, now); stesso nome = continua
a.setFps(6); a.setLoop(false); // opzionale: sostituisce i valori del manifest
a.update(now);
a.draw(cx, terra, scala, flip);
a.done();                      // one-shot finita
a.changed();                   // il frame è cambiato dall'ultima volta
anim::drawLoop("run", cx, terra, scala);   // loop senza stato, orologio condiviso
```

---

## 6. Aggiungere nuovi sprite (senza toccare il motore)

1. Metti la tavola o il PNG in `assets_src/` (le tavole in `assets_src/boards/`).
2. In `assets_manifest.json`, nella voce dell'animazione (o una nuova in
   `pepita.animations`), indica `source.board`, `source.band` (riga della tavola
   `[x0, y0, x1, y1]` in pixel), `frames`, `fps`, `loop`, e porta `status` a
   `"ready"`. Nome: al massimo 9 caratteri.
3. `python3 tools/asset_pipeline/extract.py MODEL_DIR` (con `EDSR_x3.pb`) crea
   i frame RGBA, lo spritesheet e `frames.json`. Per una tavola a fondo chiaro
   aggiungi `"matte": "rembg"` nella sorgente.
4. `python3 tools/asset_pipeline/build.py` rigenera `assets/renders.bin`.
5. `bash tools/screen_preview/build.sh` per le anteprime e le GIF
   (`docs/anim_*.gif`), poi compila e carica il firmware.

Se lo stato è già in `pepita.states`, la nuova animazione compare da sola al posto
del render statico. Da una cartella di PNG già pronti (un file per frame) basta
scrivere a mano `frames.json` e saltare il punto 3.

Dipendenze Python: `rembg[cpu] opencv-contrib-python-headless<5 imagequant pillow scipy numpy`.

---

## 7. Asset non ancora disponibili (placeholder)

Nessun file o percorso è stato inventato: le voci con `"status": "pending"` nel
manifest sono visibili sulle tavole ma non ancora estratte; il campo `fallback`
dice cosa usa il firmware nel frattempo.

- **Pepita:** happy, curious, eat, sleep, jump, bark (righe già individuate per
  happy e jump), più blink, scodinzola, respiro, camminata, corsa a 8 frame,
  gioca con la pallina, si gratta, starnuto, sbadiglio, beve, bagnetto, si
  scrolla, veterinario, malata, sorpresa, "Brrr!", bentornato, trucchi.
- **Accessori** (12, anche come overlay): oggi render dei mockup (acc4–acc8,
  santa) o disegno procedurale.
- **Oggetti** (16), **minigiochi** (20 elementi), **UI** (27 icone), **effetti**
  (9), **sfondi** (5): oggi l'atlante `ic::` e gli sfondi JPEG già nel firmware.
- **Mancano del tutto:** i PNG singoli del pacchetto (~454 file citati sulle
  tavole). Se li hai, mettili in `assets_src/` e la pipeline li usa direttamente,
  con una qualità migliore dei ritagli.

### Minigiochi

Restano già separati: logica, punteggi e timer in `src/games.cpp`; disegno,
animazioni e schermate di risultato in `src/ui_games.cpp`. Gli elementi grafici
dedicati di ogni gioco andranno in `assets_src/minigames/<gioco>/` e nel
manifest (`minigames.items`), con lo stesso flusso.

---

## 8. Test della fase 1 sull'orologio

1. Flash via USB (`pio run -t upload`).
2. Home: Pepita respira sul tappeto (idle, 4 frame a 3 fps).
3. Menu → Giochi → *Acchiappa la pallina*: Pepita corre (6 frame a 10 fps).
4. Console seriale, comando `status`:
   - `UI ... fps, last frame N us`: frame rate e tempo per frame;
   - `Sprites : D/12 decoded in PSRAM, ... KB, PSRAM free ... KB`: memoria
     usata dagli sprite.
5. Controlla bordi e trasparenza su sfondo stanza, parco e nero.

Solo dopo l'ok si passa agli altri asset (fase 2).
