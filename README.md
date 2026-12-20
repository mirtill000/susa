# CavieBuddy: AI virtual pet for the M5Stack StopWatch (C152)

**Pepita** is a pixel-art Cavalier King Charles puppy who lives on the round
466×466 AMOLED of the M5Stack StopWatch (ESP32-S3R8, 8 MB OPI PSRAM, 16 MB
flash). She talks through the **Anthropic Claude Messages API**, grows up as
you look after her, sleeps at night, remembers what you tell her and reminds
you to take care of yourself. When Wi-Fi or Claude are unavailable, a
deterministic offline brain answers instead.

Version 3.0 turns her into a real pet **and** a small wrist assistant: an arcade
with 7 games, kibble coins, daily challenges, a shop with decor and clothes,
live weather and seasons, a bond that depends on you, a vet, tricks on voice
command, notes, shopping list, to-dos, voice reminders, quick questions,
morning briefing, wrist tools, iCal calendar and phone notifications.

![All screens, rendered by tools/screen_preview](docs/screens.png)

**3.1 – realistic Pepita, made for the AMOLED.** Pepita is no longer pixel art:
she has fur, wavy ears, glossy eyes and soft shadows, and she is lit like the
scene around her. In daylight she gets a warm edge light, gold at sunset, and at
night she is lit only by a blue moonlight rim on pure black. The moon has a
halo and fireflies glow around her. Black pixels on an AMOLED are switched off,
so the lights really stand out. The old pixel-art look is still one setting
away (panel → *Aspetto di Pepita*).

**3.2 – smoother Pepita, sleep sounds and festivities.**

![3.2: blink, springy ears, sleeping face, Relax, Christmas and Halloween](docs/novita_3_2.png)

- **Ears and eyelids are separate layers now.** Her ears hang from a pivot and
  swing on a spring: they fly up at the top of a jump or a tap-bounce and
  stretch on landing. She blinks in steps (eyelids at ⅓, ⅔, shut, back up),
  and when she is drowsy her eyelids stay half closed.
- **Rendering:** 8-bit alpha and rim instead of 4-bit. Each layer is resampled
  with an area filter at the exact on-screen scale, so the fur no longer
  shimmers when she moves. The swinging ears use bilinear filtering, and every
  pixel goes through ordered dithering, so glows and shading show no banding.
- **Sleeping face:** brighter, with a white muzzle, lighter eye sockets and a
  moonlight that is cool but no longer blue.
- **Relax** (B → *Relax*): rain, sea waves, pink noise, fireplace, a
  music-box lullaby and a 4-7-8 breathing guide. All of them are generated live
  on the watch. There is a sleep timer with a slow fade-out.
- **Seasonal events:** Christmas, New Year, Valentine's, Easter, Halloween,
  Pepita's birthday and yours. Each one brings decorations, a hat, a greeting
  with a gift of golden kibble, and a festive touch in Claude's replies.
- **Fixes:**
  - Notices now queue by priority, so a reminder is never overwritten.
  - An ignored reminder snoozes at most 3 times (silently at night).
  - The weather and calendar back off after failures.
  - The calendar honours `EXDATE` and moved or cancelled occurrences
    (`RECURRENCE-ID`). Its download stops as soon as you talk to Pepita.
  - Answers are no longer cut at 220 characters.
  - Settings are no longer read inside the pet lock.
  - PSRAM is cleaned up properly if the avatar fails to load.

**3.3 – the watch feels you move.** The firmware now uses the accelerometer
and gyroscope (auto-detected by M5Unified; see [Motion sensor](#motion-sensor)).

![3.3: tilt games, parallax, shake after the bath, real walk, steps](docs/novita_3_3.png)

- **7 motion games** in the arcade, now with 14 games:
  - *Labirinto dell'osso* (Lv.2): roll the ball through 3 mazes to the bone.
    Watch out for the holes.
  - *Pepita equilibrista* (Lv.3): a tower of treats on her nose. Tilt to keep
    it standing in the wind.
  - *Slitta sulla neve* (Lv.4): steer the sled downhill. Dodge trees and
    snowmen, grab kibble and gifts. 3 lives.
  - *Lancia il frisbee* (Lv.2): snap your wrist, and the strength sets the
    distance. Land it in the zone and she catches it in mid-air.
  - *Pepita dice* (Lv.5): tilt left, right or forward, shake, twist. Do it only
    when the bubble says "Pepita dice".
  - *Caccia alle lucciole* (Lv.1): move the net and catch fireflies while they
    glow. The golden one is worth 3.
  - *Mano ferma* (Lv.1): keep the bubble inside a ring that keeps shrinking.
- **Parallax home:** the sky, the moon and the props slide against the tilt.
  Pepita turns her head towards it.
- **Gestures with Pepita:**
  - Shake the watch after the bath and she shakes the water off.
  - Rock it gently in the evening and she falls asleep with the lullaby.
  - Knock twice on the glass and she turns and barks.
- **Face down = do not disturb:** muted, screen off, Pepita sleeps. Turn it back
  up and she wakes with a yawn.
- **Raise to wake** (a double tap also works).
- **Quick gestures:**
  - Shake on the dice tool to roll.
  - Snap the wrist to dismiss a notification or a panel.
  - Twist the wrist to snooze a reminder by 10 minutes.
- **Real walks and steps:**
  - A pedometer counts today's steps (and keeps yesterday's).
  - *Passeggiata* opens a live walk screen: Pepita trots on the leash while
    you walk, with steps, time, distance and the daily goal (6000) on the bezel.
  - At the end you earn XP and kibble, and Claude comments on the walk.
  - Also new: a *Cammina N passi* daily challenge, steps on the watch face,
    and yesterday's steps in the morning briefing.
- **Fix:** the seasonal note no longer overwrote the event field sent to
  Claude. It is now called `festivity`.

**Now: Pepita, the pet companion (default build).** `pio run -t upload`
flashes `src/pepita/` (env `pepita`): a tamagotchi made only of the delivered
animations and backgrounds (the same `assets/gallery.bin` and
`assets/backgrounds.bin` as the gallery).

- **Needs:** Pappa, Gioia, Energia, Igiene (0–100). They drop with real time,
  also while the watch is off (the RTC keeps UTC, Italian time zone), more
  slowly while she sleeps, when Energia comes back. State saved in NVS
  (`Preferences`, namespace `pepita`) every 5 minutes and after each action.
- **Home:** her scene (the living room, Christmas at home in December), the
  time and date, a bubble with what she needs most, four bars at the bottom.
  She rests breathing; she looks hungry under 25 Pappa and sad under 25 Gioia.
  Every few seconds she does a small gesture (blinks, wags her tail, looks
  curious, cheers). Under 8 Energia she falls asleep by herself and wakes up
  rested, never at night (22–7).
- **Menu** (swipe up or BtnB), a ring of 8 buttons:

  | Button | Animation | Scene / effect |
  |---|---|---|
  | Pappa | mangia | home |
  | Bagnetto | bagnetto | home |
  | Gioca | pallina | playroom |
  | Passeggio | cammina → corri → scodinzola | season: spring park or Japanese garden, beach, autumn park, snowy evening |
  | Nanna | dorme | playroom |
  | Trucchi | seduta, zampa, abbaia, salta, rotola | home |
  | Sfondo | – | home scene: automatic or one of the 8 |
  | Stato | – | needs, days together, counters, time and date |

  She may say no ("Non ho fame!", "Sono troppo stanca...", "Non mi va...")
  with a reaction animation.
- **Controls:**
  - tap Pepita: cuddles, or wakes her if she sleeps;
  - swipe left or BtnA: Stato; BtnA goes back elsewhere;
  - BtnPWR: screen off / on (it dims after 20 s and goes off after 45 s);
  - if the RTC was never set, the Ora e data screen opens at start.
- **Serial:** `status`, `act pappa|bagnetto|gioca|passeggio|nanna|seduta|zampa|abbaia|salta|rotola`,
  `time YYYY-MM-DD HH:MM`, `reset`.
- **PC preview:** `bash tools/pepita_preview/preview.sh` (writes `docs/pepita.png`
  and `docs/pepita.gif`).

![pepita](docs/pepita.png)

**The animation gallery** is still there: `pio run -e gallery -t upload`
(`src/gallery/`, env `gallery`). It shows the animations one per page: swipe
left / right (or BtnA / BtnB) to
browse, tap (or BtnPWR) to pause. The list, with what each animation must show,
is [docs/ANIMAZIONI.md](docs/ANIMAZIONI.md) (from `animations/catalog.json`);
delivered animations live in `animations/<id>/` exactly as zipped, and
`tools/anim_gallery/pack.py` packs them into `assets/gallery.bin`. The
complete pet firmware is untouched: `pio run -e m5stopwatch -t upload`.
PC preview: `bash tools/anim_gallery/preview.sh`.

![gallery](docs/galleria.png)

Backgrounds: the animations play over a full-screen scene, Pepita standing on
its rug. Swipe up / down (or hold BtnA / BtnB) to change it; after the last
one comes "none" (black). The sets live in `backgrounds/<set>/` exactly as
zipped, listed with their Italian names in `backgrounds/catalog.json`
(`terra_y` = the row Pepita's paws stand on); `tools/anim_gallery/pack_bg.py`
makes `assets/backgrounds.bin` (JPEG, decoded once per change into PSRAM).

![backgrounds](docs/sfondi.png)

**3.10 – asset pack, phase 1: animations.** The boards of the "CavieBuddy 3.3
Asset Pack" are in `assets_src/boards/`, described by `assets_manifest.json`.
`tools/asset_pipeline/` cuts the frames out of them (RGBA PNG originals +
regular-grid sprite sheets) and packs them into `assets/renders.bin`; the new
`anim::SpriteAnimator` (`src/sprite_anim.*`) plays them (frames, fps, loop or
one-shot from the manifest, switched in real time with her state). Now in:
**idle** (Home and wherever she sits quietly, 4 frames) and **run** (every
game and scene where she runs, 6 frames). The other states keep the mockup
renders until their frames are extracted. Details, sizes, frame maps and how to
add sprites: [docs/ASSETS.md](docs/ASSETS.md).

![idle](docs/anim_idle.gif) ![run](docs/anim_run.gif)

**3.9 – Pepita is the dog of the mockups.** The procedural "plush" avatar is
replaced by the Cavalier of the mockup images, cut out of them (×3
super-resolution + background removal, see *Pepita from the mockups*). Every
state, care scene, trick, accessory and the Level Up use the pose of their
mockup at the same place; the other screens use the same poses scaled. At
Christmas the home shows the whole Pepita with the mockup's Santa hat. Poses
are static. **The partition table changed: flash 3.9 over USB; the diary and
stats on LittleFS start again from zero.** Also fixed: a boot loop (stack
overflow in the avatar pack inflate, now on the heap).

![3.9: mockup on top, firmware below](docs/novita_3_9.jpg)

**3.8 – every screen from the mockups.** The screens of the mockup "Tutte le
schermate e le funzionalità" are now on the watch, as static pictures
(animations come later).

![3.8: mockup on top, firmware below](docs/novita_3_8.jpg)

- **States and moods:** Pepita in the evening room, with a small mark for each
  mood: heart, "?", "!", food cloud, "z z Z", ice bag and thermometer.
- **Care scenes:** a title with an icon at the top and a pink button at the
  bottom. The scenes are *Mangia*, *Gioca*, *Passeggiata*, *Bagnetto*,
  *Veterinario*, *Bentornato* and *Regalo*, each with large drawn objects
  (bowl, ball, tub with bubbles, first-aid kit, gift).
- **Voice tricks:** each trick has its own marks and a microphone with the
  trick's name.
- **New cover screens:** *Sala giochi* (ball and bone, "Gioca") and *Negozio*
  (little shop, "Entra") come before the cards.
- **Pages and panels:**
  - New *Progressi* page.
  - *Attività di oggi* with check boxes.
  - Pomodoro with the big tomato and "Avvia".
  - *Level Up!* with a ribbon.
  - *Meteo* with the Duomo at sunset.
  - *Impostazioni* with glass rows.
  - *Trucchi* as round buttons.
  - *Parla con Pepita* with the waveform.
  - *Relax* with the sunset for *Respira con Pepita 4-7-8*.
  - *Stile* with the *Accessori* grid.
- **Menu:** six glass buttons around *Cura Pepita*. There are two pages: swipe
  or press A to turn the page.
- **Status bar:** Wi-Fi, a large clock, and the battery only when it matters.
  The page dots are white and grey.
- **Memory and flash:**
  - The icons are stored as a palette (about 700 KB of PSRAM instead of RGBA).
  - The avatar pack is zlib-compressed and unpacked at boot.
  - Flash use is 85.7%.

**3.7 – daily-life pages from the mockup.** *Stato*, *Agenda*, *Strumenti*,
*Cronometro*, *Pomodoro* and *Memoria* now follow the "Vita quotidiana"
mockup.

![3.7: Stato, Agenda, Strumenti, Cronometro, Pomodoro and Memoria](docs/novita_3_7.png)

- **Smooth text:** anti-aliased Inter and DejaVu Serif fonts in VLW format
  (`tools/fonts/build_fonts.py` → `assets/fonts/`, licences in
  `assets/fonts/LICENSES.txt`).
  - M5GFX blends them on the canvas.
  - Accents and ° are real glyphs; `txt::` passes UTF-8 straight through.
- **Glossy icons:** 35 icons drawn by `tools/icons/build_icons.py` into
  `assets/icons.png`, with the rectangles in `src/ui_icons_data.h`.
  - The atlas is decoded once into PSRAM.
  - `ic::draw` alpha-blends them on the canvas.
- **Anti-aliased shapes** (`src/ui_aa.*`): discs, rings, rounded rectangles
  and outlines, arcs with round caps, lines, triangles and soft shadows.
- **The pages:**
  - pure black background;
  - titles at the top with their icon;
  - Pepita big on *Stato* and *Memoria*;
  - square tabs in the Agenda;
  - glass discs in Strumenti;
  - laps card and round buttons in the Cronometro;
  - round-capped ring and tomatoes in the Pomodoro;
  - two-line fact cards in Memoria.
- **Page dots:** yellow for the current page, on every page.
- **Previews:** `121`–`126` show the six pages with the mockup's data.
- **Flash:** the image uses 96 % of the 3.5 MB app slot. Fonts and icons
  add about 310 KB.

**3.6 – the new Home.** The first screen now follows the Home mockup.

![3.6: the new Home, cosy room with Pepita on the rug](docs/novita_3_6.png)

- **A cosy room** (`tools/room_lab/build_rooms.py`):
  - plum walls, a dark curtain and a dark wood floor;
  - on the left a backlit plant, a sideboard and a pouf;
  - on the right a table lamp that glows warm by day and in the evening and
    is off at night (blue moonlight instead);
  - a round red and cream striped rug in the middle.

  The window with the live sky is gone from Home.
- **Pepita is much bigger** (scale 8 for an adult, 7 young, 6 puppy). She sits
  on the rug with a soft contact shadow, lit by the lamp.
- **Lighter top bar:**
  - Wi-Fi and the time, with the compact weather ("☀ 18°") underneath;
  - the battery shows up only when it is low (< 20 %) or charging;
  - name, level, the 5 hearts and the page dots are no longer on Home.
    Name and level are still on the *Stato* page, and the dots appear on the
    other pages.
- **Scenes resized for the bigger dog:**
  - a porcelain tub with gold feet and foam for the bath;
  - the bowl on the rug next to her paws;
  - the running, rolling and play-dead poses touch the rug;
  - the curled-up sleep on the cushion fits the rug;
  - the scene caption moved under the rug so it does not cover her paws;
  - a soft shadow under the jump;
  - in the conversation she sits on the rug under the speech bubble.
- New previews: `119_home_pixel_art`, `120_home_low_battery`
  (`105_home_rain_window` is now `105_home_rain`).

**3.5.1 – more Wi-Fi networks.** You can save up to **5 Wi-Fi networks**
(home, office, phone hotspot...) in the setup page or in the web panel
(*Impostazioni → Reti Wi-Fi*).
- Each network has a name, a password (empty = unchanged) and a *rimuovi* box.
- When the watch is offline it scans and joins the strongest saved network in
  range. If none is visible (hidden networks), it tries them in turn.
- *Impostazioni → Wi-Fi* on the watch shows the current network and how many
  others are saved ("Casa-WiFi +2").
- Serial console:
  - `wifi <ssid> [pass]`: sets the main network;
  - `wifiadd <ssid> [pass]`: adds another network;
  - `wifidel <ssid>`: forgets a network;
  - `wifilist`: lists the saved networks;
  - `status`: shows the saved networks.

**3.5 – the arcade gets the new look.** The 14 mini-games follow the games
mockups.

![3.5: restyled mini-games, intro and "Bravo!" result](docs/novita_3_5.png)

- **Painted backgrounds** (`tools/room_lab/build_games.py`): a summer meadow
  (*Acchiappa la pallina*, *Corsa nel parco*, *Pepita equilibrista*, *Lancia il
  frisbee*), a night garden with the moon (*Caccia alle lucciole*), a snowy
  slope (*Slitta sulla neve*), a lawn of grass tiles (*Scava l'osso*) and a
  wooden board (*Labirinto dell'osso*). The other games use the dark glass page.
- **Shared HUD:** a stopwatch chip with the time left, a coloured arc on the
  bezel, hearts for the lives, and translucent chips that stay readable on the
  pictures.
- **Glowing details:** fireflies, rhythm paws, lit Simon paws, the reflex ball,
  bones and gifts glow; balls, trees and Pepita cast soft shadows.
- **Per game:**
  - *Riflessi*: Pepita peeks from below and the ball glows with rays ("ORA!").
  - *Lancio rotante*: Pepita on the left watches a dial with the green zone
    and a yellow pointer; the ball flies from her mouth.
  - *Zampe in memoria*: four glossy paws in a 2 × 2 grid with a "3/5" counter.
  - *Ritmo a quattro zampe*: glowing paws, "Combo xN" and "Perfetto!".
  - *Labirinto*: raised wooden walls with shadows.
  - *Equilibrista*: a danger gauge on top.
  - *Pepita dice*: a purple speech bubble and a time bar.
  - *Mano ferma*: a glossy bubble and an orange progress arc.
  - Bigger Pepita in *Acchiappa la pallina* and on the sled.
- **Intro** with the game's background, its level and your record; **result
  screen** with the arched "Bravo!", rays, Pepita and the earned "+N XP" and
  kibble.

**3.4 – a cosy home and a glass UI.** The whole interface was redrawn
following the new mockups.

![3.4: room backgrounds, glass UI, Level Up, Meteo, Impostazioni, Trucchi](docs/novita_3_4.png)

- **Pepita's room:** the home is now a painted room with a bookshelf, a plant,
  a lamp, a framed paw, a striped rug and a wooden floor. There are three
  versions: day, evening (lamp on) and night (moonlight).
  - The window shows the live sky: time of day, sun and moon, clouds, rain,
    snow, fog and autumn leaves.
  - The room slides with the tilt (parallax).
  - The real walk and the walk scene happen in an autumn park.
  - The backgrounds are JPEGs made by `tools/room_lab/build_rooms.py`. They are
    linked into the firmware and decoded once into PSRAM (`src/backdrop.*`).
- **Glass UI kit** (`src/ui_kit.*`), used by every page:
  - dark plum background with soft rings;
  - headers with an icon;
  - pink pill buttons, translucent cards, gradient discs;
  - toggles, checkboxes and bars.
- **Redesigned pages:**
  - *Stato*: portrait on the left, bars on the right.
  - *Agenda*: a row of tab icons.
  - *Strumenti*: four gradient discs.
  - *Cronometro*: a lap card and three round buttons (Giro, Azzera, play/pause).
  - *Pomodoro*: a ring, the session tomatoes, and side play/stop buttons.
  - *Memoria*: facts as pills.
  - Also redrawn: *Stile*, menu, notices, voice, *Sala giochi* (tiles with
    *Gioca!*), *Negozio* (price and *Compra*), *Attività di oggi* (checklist),
    *Relax* and the walk.
- **New screens:**
  - *Level Up!*: rays, arched title, a pink ribbon with the level and
    confetti. Tap to continue.
  - *Meteo* (8th page): city, temperature, sky and skyline that change with
    the time and the weather, min/max and rain chance.
  - *Impostazioni* (menu): audio on/off, brightness in three levels (saved),
    Wi-Fi (opens the setup), language (it / en / it+en) and info (version and IP).
  - *Trucchi* (menu): the 7 tricks as buttons.
  - Care scenes get a header with an icon and a caption pill ("Mangia", "Gioca"...).
- **Menu with 12 items:** Pappa, Gioco, Passeggiata, Bagnetto, Trucchi,
  Sala giochi, Negozio, Attività, Veterinario, Buongiorno, Relax, Impostazioni.

## Features

| | |
|---|---|
| **Home** (mockup) | Status bar (Wi-Fi, clock, battery), the dog, "Pepita ♡ Lv.N", 5 hearts = overall wellbeing |
| **Scenes** | Rest on the cushion with zZ, happiness sparkles, hunger thought bubble with the bowl, play (running + tennis ball), walk (trees + red leash), bath (tub + bubbles), eating |
| **Conversation** | Speech bubble with typewriter effect, what you said, purple waveform |
| **1 · Day/night cycle** | NTP + hardware RTC. From bedtime (default 22:30) to wake-up (7:00) she sleeps on her cushion, stars twinkle, the screen goes very dim, needs decay slowly, no automatic Claude calls or nagging. She yawns before bedtime and says good morning when she wakes up |
| **2 · Growth** | XP from every interaction, game and Pomodoro. Levels → stages *Cucciolo* (Lv.1), *Giovane* (Lv.5), *Adulto* (Lv.10), *Campione* (Lv.20, crown). The dog gets bigger and Claude's personality changes with the stage. Accessories unlock with the level: red collar, blue bow tie (Lv.5), green bandana (Lv.8), beanie + sunglasses (Lv.12) |
| **3 · Memory** (light) | Claude can store short facts about you (max 4, e.g. "Il tuo gatto si chiama Leo"). They're sent back in every request and shown on the *Memoria* page |
| **4 · Voice chat** | Hold A, speak, release: 16 kHz audio from the ES8311 mic → speech-to-text (Deepgram) → Claude → reply bubble |
| **5 · Mini-games** | *Acchiappa la pallina* (drag the dog to catch tennis balls, 30 s) and *Riflessi* (tap when the ball appears, best of 3). Records, XP and Claude comments the score |
| **7 · Reminders + Pomodoro** | Affectionate reminders (water, stretch, eyes, breathe) every N min during the day. Needs become questions with ✓/✗ ("Passeggiata?", "Pappa?", "Bagnetto?", "Pepita vuole giocare!"). Pomodoro timer page (25/5 min) with a celebration at the end |
| **9 · Phone setup** | First boot (or *Impostazioni → Wi-Fi* in the menu): Wi-Fi access point with QR code + password on the screen, a captive page for Wi-Fi (up to 5 networks), keys, name, language, gender, night window, reminders |
| **10 · OTA + diary** | `http://caviebuddy.local` (user `admin`): stats, chart of the last days, diary of every reply, memories, settings, firmware upload. `pio run -e ota -t upload` works too |

### New in 3.0

| | |
|---|---|
| **Arcade room** (B → *Sala giochi*) | 7 touch games (plus 7 motion games in 3.3), unlocked by level: *Acchiappa la pallina*, *Riflessi* (Lv.1), *Lancio rotante* (Lv.2: the aim spins around Pepita, tap when it points at the bone), *Zampe in memoria* (Simon, Lv.3), *Scava l'osso* (dig a 5×5 garden, numbers tell how far the bone is, Lv.4), *Corsa nel parco* (runner, tap to jump, Lv.6), *Ritmo a quattro zampe* (tap on the beat, Lv.8). Records in NVS, Claude comments every score |
| **Kibble coins** | Earned in games (max 12 per round), from care actions, daily challenges and gifts. Spent in the shop and at the vet (10) |
| **Daily challenges + streak** | 3 new challenges every day (water, meals, walks, notes, game scores…). +10 coins each, a bonus when all 3 are done, a streak counter for consecutive days |
| **Livelier animations** | Tail wagging, blinking, head tilt, sniffing, scratching, stretching, yawning, a bounce when you tap her, 7 tricks (*seduta*, *zampa*, *rotola*, *salta*, *abbaia*, *gira*, *fai il morto*) |
| **Environments** | The sky follows the time of day (dawn, day, sunset, evening, night) with the sun moving along an arc. Real weather from Open-Meteo for your city: clouds, rain, snow, fog, storm flashes, and she wears the raincoat when it rains. Seasons: falling leaves, spring flowers, summer butterflies and fireflies |
| **Shop + decor** (B → *Negozio*) | Party hat, flower crown, scarf, raincoat; blue/pink cushion, rug, toy bone, kennel. Clothes are worn from the *Crescita e stile* page |
| **Watch face** | Big clock, date, weather, next calendar event and a little Pepita. Choose it in the panel (*Schermo a riposo → Quadrante orologio*, the default): it appears when the screen dims |
| **Bond** | A fifth bar on *Stato e bisogni*. It grows with every interaction and slowly drops if you ignore her for hours. A high bond unlocks a daily gift; Claude's tone depends on it. She welcomes you back after a long absence |
| **Name + voice commands** | "Pepita!" makes her bark and come. Tricks, notes, lists and reminders are recognised **on the watch** before Claude is called (see below) |
| **Health / vet** | Hunger ≥ 90, hygiene ≤ 10 or energy ≤ 5 for 2 hours → she gets sick (thermometer, low energy, sad). She asks for the vet; B → *Veterinario* cures her |
| **Voice notes, lists, reminders** | Hold A and dictate: "prendi nota: il codice del cancello è 4521", "aggiungi latte, uova e pane alla lista della spesa", "devo chiamare Marco", "ricordami alle 18 di chiamare Marco" / "tra 20 minuti di…" / "domani alle 8 e mezza…". The *Agenda* page has 5 tabs (Note, Spesa, Da fare, Promemoria, Calendario): tap = done/read, hold = delete. Reminders ring with a ✓ / +10' notice |
| **Quick questions** | Ask anything ("quanto dista la Luna?"): Claude answers in her bubble and a full answer page |
| **Morning briefing** (B → *Buongiorno*, also automatic when she wakes up) | Weather, first events, open to-dos, shopping and reminders, and a line from Pepita |
| **Wrist tools** (*Strumenti* page) | Stopwatch with laps, 3 kitchen timers, water counter (8 glasses/day, also feeds the water reminders), dice and coin |
| **Calendar** | Any iCal URL (Google Calendar "secret address in iCal format", iCloud public calendar, Outlook ICS). Today/tomorrow events on the Agenda, in the briefing, on the watch face, plus a notice 10 min before |
| **Phone notifications** | `POST /api/notify` from Tasker / MacroDroid (Android) or Shortcuts (iPhone): she barks and shows the message (see below) |

Italian accented letters (à è é ì ò ù) are drawn correctly although the GFX
fonts are ASCII-only (`src/ui_text.cpp` adds the accent strokes).

## Project layout

```
platformio.ini            ESP32-S3, 16 MB flash, OPI PSRAM, USB-CDC, libs, env:ota
partitions_custom.csv     nvs | otadata | app0 5 MB | app1 5 MB | LittleFS 5.9 MB | coredump (3.9)
include/config.h          every default (model, timings, night window, layout...)
include/secrets.h.example optional compile-time defaults (git-ignored secrets.h)
src/
  main.cpp                setup, UI task (core 1), input, serial console
  ui_renderer.*           all screens (home, scenes, pages, menu, notices, games, setup)
  avatar.*                realistic Pepita: layer compositing, time-of-day light, glow
  pet_art.* sprite_data.h dog poses (realistic layers or pixel art), accessories, icons
  ui_text.*               UTF-8 text with Italian accents, round word-wrap
  pet_state.*             stats, XP/levels, memory, wishes, notices, offline brain, NVS
  ai_task.*               AI task (core 0): Wi-Fi, NTP, Claude, voice, diary
  claude_client.*         Messages API request/response (structured JSON output)
  voice.*                 push-to-talk recording (PSRAM) + speech-to-text upload
  net_http.*              HTTPS POST on ESP-IDF esp_http_client (verified TLS)
  companion.*             day/night transitions, reminders, needs -> questions, Pomodoro
  games.*                 the 14 games (logic, records, rewards)
  ui_games.cpp            drawing of the arcade games
  motion.*                IMU: tilt, gestures, pedometer (UI task, ~100 Hz)
  ui_screens.cpp          agenda, tools, watch face, arcade, shop, challenges,
                          briefing, answers, sky/weather/seasons, decor
  ui_style.h              shared colours, fonts and timings
  ui_kit.*                glass UI kit (backgrounds, headers, pills, cards, toggles)
  backdrop.*              room / park JPEG backgrounds decoded into PSRAM
  progress.*              coins, daily challenges, streak, shop
  assistant.*             notes, shopping, to-dos, reminders (/assist.json)
  intents.*               local voice command parser (tricks, lists, times)
  tools.*                 stopwatch, kitchen timers, water, dice
  weather.*               Open-Meteo forecast + geocoding (no key)
  calendar.*              iCal download and parser
  clock_service.*         RTC restore, NTP sync, day parts, night window
  diary.*                 /diary.jsonl and /stats.csv on LittleFS (rotated)
  web_portal.*            captive setup portal, web panel, web OTA, ArduinoOTA, mDNS
  settings.*              user settings in NVS ("cfg")
  audio_sfx.*             non-blocking chimes on M5.Speaker
  relax.*                 sleep / relax sounds synthesised live (speaker channel 7)
  events.*                seasonal events and birthdays (dates, gifts, Claude note)
  mjpeg_player.*          optional MJPEG clips from LittleFS
assets/pepita.avp         realistic Pepita artwork (39 layers, ~1 MB, linked into the firmware)
assets/room_*.jpg park.jpg painted backgrounds (day / evening / night room, park)
assets/g_*.jpg            painted backgrounds of the games (meadow, night, snow, lawn, board)
tools/avatar_lab/         generator of the artwork (build_assets.py) and style studies
tools/room_lab/           generators of the room / park (build_rooms.py) and game backgrounds (build_games.py)
tools/relax_lab/          renders the relax sounds to WAV on a PC
tools/screen_preview/     renders all screens to PNG on a PC (real UI code)
tools/preview_sprites.py  renders sprite_data.h to PNG
```

## Architecture

| Task | Core | Job |
|---|---|---|
| `ui` (prio 2, 16 KB) | 1 | Buttons/touch, pet clock, reminders, Pomodoro, mini-games, microphone, ~30 fps rendering, sounds |
| `ai` (prio 1, 16 KB) | 0 | Event queue, Wi-Fi, NTP, Claude and speech-to-text HTTPS, weather and calendar refresh, offline fallback, diary, notebook and NVS writes |
| `web` (prio 1, 8 KB) | 0 | Setup access point + DNS, web panel, OTA |
| `loop()` | 1 | USB serial console |

The tasks share `gPet` (mutex-protected) and a queue. The UI renders from a
snapshot, so a 20 s network call never freezes the screen. The microphone
buffer (6 s × 16 kHz, 192 KB) and all JSON documents live in PSRAM.

**Claude request.** System prompt with name, gender, breed, personality per
stage and language. User turn = JSON with event, stats (incl. hygiene), level,
stage, local time, day part, hours since the last walk, memories, what you said,
game score. `thinking: disabled`, `effort: low` and a `json_schema` structured
output force exactly:

```json
{"reply":"...","mood":"happy|curious|sleepy|hungry|alert",
 "delta_hunger":0,"delta_happiness":0,"delta_energy":0,"delta_hygiene":0,
 "remember":"", "wish":"none|play|walk|food|bath|sleep|vet",
 "answer":"", "action":{"type":"none|note|todo|shopping|reminder","text":"","when":""}}
```

`answer` carries the full reply to a question; `action` lets Claude file a note
or reminder that the local parser did not catch. The user turn now also holds
the date, bond, sickness, the current weather, the trick asked for and, for the
briefing, today's facts.

Errors (401, 429/529 with `retry-after` back-off, 5xx, timeouts, `refusal`)
fall back to the offline brain. Change the model with `CLAUDE_MODEL` in
`include/config.h` (default `claude-haiku-5-5`; the notes there list the flags
other models need).

**Voice.** Claude's API doesn't take audio, so the clip is transcribed first by
Deepgram (`nova-3`, Italian or English). Your voice is sent to Deepgram for
that; nothing is stored on the watch. Any other service with a "POST a WAV,
get JSON" API can be used by changing `STT_URL_BASE` / `STT_AUTH_PREFIX` and the
`transcript` path in `src/voice.cpp`.

## Setup and flashing

```bash
pip install platformio
pio run -t upload          # flash over USB-C (hold the side button while plugging in if needed)
pio device monitor         # serial console @115200
```

1. On first boot (no Wi-Fi saved) the watch shows **Configurazione**: a QR
   code, the network `CavieBuddy-XXXX` and its password.
2. Scan the QR with the phone camera (or join the network by hand). The setup
   page opens by itself; otherwise open `http://192.168.4.1`.
3. Fill in Wi-Fi (2.4 GHz), the Anthropic API key
   (<https://platform.claude.com/> → API keys), optionally the Deepgram key for
   voice, an **admin password**, the pet's name, language and night window.
   Press *Salva e collega*.
4. The watch joins your Wi-Fi. From then on the panel is at
   **`http://caviebuddy.local`** (user `admin`, your admin password; on Android
   use the IP printed by `status`).

You can reopen setup any time from the menu (B → gear icon) or with `setup` on
the serial console. Keys are never shown in full anywhere (masked as
`sk-ant-...ABCD (108)`).

`include/secrets.h` is optional: copy `include/secrets.h.example` if you prefer
compile-time defaults. Values set from the phone override it.

**Firmware updates without a cable:** web panel → *Aggiornamento firmware* →
upload `.pio/build/m5stopwatch/firmware.bin`, or

```bash
export CAVIEBUDDY_ADMIN_PASS='your-admin-password'
pio run -e ota -t upload
```

### Weather, calendar and phone notifications

- **Weather:** in the panel set *Città per il meteo* (e.g. `Milano`). The watch geocodes it
  once with Open-Meteo and refreshes the forecast every 30 min. No key needed.
- **Calendar:** paste an iCal (`.ics`) URL in the panel's iCal field. Google
  Calendar: settings → your calendar → *Secret address in iCal format*. Leave
  the field blank to keep the current URL, type `-` to remove it. Refreshed
  every 15 min; `cal` on the serial console forces it.
- **Phone notifications:** any automation app can forward a notification with
  an HTTP POST (admin user and password of the panel, phone on the same Wi-Fi):

  ```bash
  curl -u admin:YOUR_ADMIN_PASS -X POST http://caviebuddy.local/api/notify \
       -d app=WhatsApp -d title=Giulia -d text="Stasera pizza alle 20?"
  ```

  JSON (`{"app":"…","title":"…","text":"…"}`) works too.
  - *Android, MacroDroid:* trigger *Notification received* (choose the apps) →
    action *HTTP request* POST to `http://<watch IP>/api/notify`, basic auth,
    body `app=[notification_app_name]&title=[notification_title]&text=[notification]`.
  - *Android, Tasker:* profile *Event → UI → Notification* → task *HTTP
    Request* with the `%evtprm` variables.
  - *iPhone, Shortcuts:* iOS doesn't let apps read other apps' notifications,
    so use personal automations (e.g. *When I receive a message from…*, *When
    an alarm stops*, arriving home) with *Get contents of URL* → POST, JSON body,
    header `Authorization: Basic …`.

  The panel's *Notifiche dal telefono* section shows the exact address.

The partition table changed in 2.0 (two app slots for OTA): the first flash of
2.0 must be done over USB. NVS (pet, settings) is kept.

It changed again in **3.9**: the two app slots grew from 3.5 to 5 MB to hold
Pepita's renders (about 830 KB), and LittleFS moved and shrank to 5.9 MB.
Flash 3.9 **over USB** (an OTA from an older layout cannot work). NVS (pet,
level, settings, Wi-Fi, keys) is kept; LittleFS is reformatted once on the
first boot, so the diary and the stats chart start again from zero (download
them from the web panel first if you want to keep them). Image: about 4.0 MB
of 5 MB.

Build-tested with the pioarduino platform 54.03.20 (Arduino-ESP32 3.2.0, IDF
5.4), M5Unified/M5GFX 0.3.1, ArduinoJson 7.4.2, JPEGDEC 1.8.5: 59 KB static
RAM, 1.76 MB image (of 3.5 MB per slot). M5Unified/M5GFX ≥ 0.3.1 are required
for the StopWatch.

## Controls

| Input | Action |
|---|---|
| **A** click | next page: Home → Stato e bisogni → Agenda → Strumenti → Pomodoro → Memoria → Crescita e stile |
| **A** hold | push-to-talk: speak, release to send (max 6 s) |
| **B** click | action menu: Pappa, Gioco, Passeggiata, Bagnetto, Trucchi, Sala giochi, Negozio, Attività, Veterinario, Buongiorno, Relax, Impostazioni |
| **B** hold | mute / unmute |
| Notifications | **B** or ✓ = yes, **A** or ✗ = no (or tap) |
| Swipe left/right | change page |
| Tap the dog | cuddles |
| Pomodoro page | tap to start/stop |
| Style page | arrows = choose accessory, tap the dog = wear it (if unlocked or bought) |
| Agenda page | arrows = tab, swipe up/down = scroll, tap = done / read note, hold = delete |
| Tools page | tap a tool; power button or the ◀ arrow = back to the grid |
| Arcade / Shop | arrows or swipe = choose, tap the centre = play / buy / place |
| Relax | arrows = choose the sound (switches at once while playing), tap the centre = play / stop, *Timer* chip = off → 15 → 30 → 60 min, *Vol* chip = 3 levels. Sounds keep playing when you leave the screen |
| Reminder notice | ✓ = done, +10' = snooze 10 minutes |
| Power button click | back to Home / quit a game |
| Walk screen | *Fine* or the power button ends the walk (A/B do nothing, so a sleeve cannot end it) |

The screen dims after 45 s (very dim at night); the first touch only wakes it.

**Gestures** (only when a motion sensor is found):

| Gesture | Action |
|---|---|
| Raise the wrist / double tap | wake the screen |
| Face down on the table | do not disturb: muted, screen off, Pepita sleeps; face up = awake |
| Double tap on the glass (home) | call Pepita: she turns and barks |
| Shake (home, within 2 min of the bath) | she shakes the water off |
| Gentle rocking for a few seconds (home) | evening: she falls asleep and the lullaby starts; daytime: she enjoys it |
| Shake (Tools → dice) | roll the dice / flip the coin |
| Wrist snap | dismiss a notification (not questions or reminders) or close an answer / briefing / note |
| Wrist twist (reminder on screen) | snooze 10 minutes |

## Screen previews on a PC

```bash
sudo apt install libsdl2-dev   # macOS: brew install sdl2
pip install pillow
tools/screen_preview/build.sh  # -> tools/screen_preview/shots/*.png, docs/screens.png
```

It compiles the real `ui_renderer.cpp` / `ui_screens.cpp` / `ui_games.cpp` / `pet_art.cpp` / `ui_text.cpp` / `ui_kit.cpp` / `backdrop.cpp` against
M5GFX's desktop backend and renders 118 scenes (`preview.cpp`). Edit the pixel
art in `src/sprite_data.h` and check it in seconds.

## Pepita from the mockups (3.9)

Since 3.9 the dog on the watch is not drawn by the firmware any more: she is
the Cavalier of the mockup images, cut out of them.

- `tools/render_lab/extract.py MOCKUP_DIR [MODEL_DIR] [names...]` crops every
  circle of the mockup sheet (states, care scenes, tricks, accessories, level
  up, the Christmas event), upscales it ×3 with EDSR (OpenCV `dnn_superres`),
  removes the background with `rembg` (isnet, u2net for a couple of poses),
  trims pills, captions and floors, and writes `sprites/<pose>.png` plus
  `sprites/index.txt` (the pose's top-left corner on the 466 px screen, i.e.
  the same place as in the mockup).
- `tools/render_lab/santa.py` cuts only the Santa hat out of the Christmas
  close-up and moves it onto the head of the home pose (similarity fitted on
  eyes and nose), so at Christmas the home shows the whole Pepita with the hat.
- `tools/asset_pipeline/build.py` (also run by `tools/render_lab/pack.py`) quantizes each sprite to its own 256-colour
  palette (imagequant) and zlib-packs them into `assets/renders.bin` ("RND1"),
  embedded in the firmware.

On the watch `rnd::` (in `src/ui_aa.cpp`) decodes a pose on demand into PSRAM
(4-slot cache) and draws it 1:1 at the mockup place or scaled with bilinear
filtering (other screens, games, Stile, Level Up). The firmware still draws
the marks and props of each mockup screen (hearts, "?", "!", zZ, bubbles,
thermometer, leash, medkit...). The poses are static: no blinking or ear
movement. With *pixel art* selected in the settings, the old pixel dog is used.
If `renders.bin` is missing or a pose is not found, the procedural avatar
below is the fallback.

Needs, in a Python venv: `rembg[cpu] opencv-contrib-python-headless<5
imagequant pillow scipy`, plus the EDSR model files (`EDSR_x3.pb`) from
github.com/Saafke/EDSR_Tensorflow.

## The realistic avatar

`tools/avatar_lab/build_assets.py` draws Pepita procedurally with signed
distance fields, a key light, fur strand noise and soft cast shadows, at 2×
supersampling. It cuts her into layers that the watch composes like a puppet:

- **Sitting, front view:**
  - tail (3 wag positions), body, body with raised paw, paw, head
  - left and right ear, as separate layers
  - 5 eyes (open, happy, closed, big, sad) and 2 eyelid layers (⅓ and ⅔
    closed). The eyelids are cut out of the head's own fur colour, so they
    match it exactly.
  - 4 mouths (smile, tongue, open, flat)
  - every accessory, drawn in matching style, plus the crown and the event
    hats (Santa, witch, bunny ears)
- **Side view:** 4 gallop frames for running, walking, playing and the arcade
  games.
- **Sleeping:** curled up on the cushion.

Each pixel ("AVP3" pack) is stored as RGB565 premultiplied by alpha, plus 8
bits of alpha and 8 bits of "rim" (how much the surface faces away). Rows are
span-encoded, so transparent areas take no space.

At boot the layers are decoded into PSRAM as premultiplied RGBA8888 plus rim,
at full and half size (about 2.9 MB). `src/avatar.cpp` blends them into the UI
canvas:

- **Plain placements** use a copy of the layer resampled with an area filter at
  the exact scale. The copies are kept in a 1.5 MB LRU cache, and each one is
  built once, the first time a page draws Pepita at that size. Every position
  shows the same pixels, so the fur does not shimmer.
- **Transformed layers** (the springy ears, enlargements) are sampled
  bilinearly through an affine transform, at sub-pixel precision.
- **Output:** every pixel is lit (the colour is multiplied by the light of the
  moment, then the rim light is added) and written through a 4×4 ordered
  dither. The dither thresholds stay inside one RGB565 step, so the background
  under a soft edge is never re-noised.

One set of artwork gives dawn, day, sunset, evening and night. The same module
draws additive glows (sun, moon halo, fireflies, blush, event lights).

The ears hang from fixed pivots (`av::kEarPivot*`, printed by the generator).
`UiRenderer::earPhysics` turns the dog's vertical acceleration into a damped
spring that drives the swing and the stretch. Pepita's height on screen is
tracked with sub-pixel values, so a 1-pixel breathing step does not make the
ears twitch.

To change the look, edit `build_assets.py`, run
`python3 tools/avatar_lab/build_assets.py --preview` (numpy, scipy, Pillow),
then rebuild. `assets/pepita.avp` is embedded by `board_build.embed_files`.

The realistic avatar needs the canvas render mode, because it has to read the
pixels under her to blend. The firmware switches to it automatically, which
costs about 430 KB more PSRAM. If you choose `render direct` on the serial
console, the pixel art comes back.

## Relax sounds

`src/relax.cpp` is a set of small synthesisers. They run in the UI task and
fill 250 ms blocks of 16 kHz PCM, queued on M5.Speaker channel 7 with three
rotating buffers. They mix with the chimes, so no audio files are needed:

- **Rain:** pink-noise hiss with gusts, plus drops and plinks.
- **Sea waves:** brown noise whose filter opens as each wave swells and breaks,
  then foam.
- **Pink noise:** Paul Kellet's filter.
- **Fireplace:** a low roar with bursts of crackles and the odd pop.
- **Lullaby:** a generative C-pentatonic music box with a bass line and a short
  echo.
- **Breathing 4-7-8:** a soft pad that rises and falls with the circle on
  screen (*Inspira 4 s, Trattieni 7 s, Espira 8 s*), with a bell at each
  change.

Sounds fade in over 2.5 s and fade out over 3 s. The sleep timer ends with a
45 s fade. While the microphone records, the speaker is released and the
sound pauses. To listen on a PC:

```bash
g++ -O2 -std=gnu++17 -Isrc tools/relax_lab/render.cpp src/relax.cpp -o /tmp/relax && /tmp/relax /tmp
```

This writes `relax_1.wav` … `relax_6.wav` (40 s each).

## Seasonal events

| Event | When | Scene | Hat |
|---|---|---|---|
| Natale | 8 Dec – 6 Jan (big day 24–26 Dec) | tree with blinking lights and a star, snow sparkles | Santa |
| Capodanno | 31 Dec – 1 Jan | tree and fireworks | Santa |
| San Valentino | 13–15 Feb (14) | rising hearts | – |
| Pasqua | Saturday – Easter Monday (computed) | painted eggs | bunny ears |
| Halloween | 25 Oct – 1 Nov (31) | glowing carved pumpkin, bats | witch |
| Pepita's birthday | the day she was first switched on, from the next year | cake with candles, confetti | party hat |
| Your birthday | panel → *Il tuo compleanno* (gg/mm) | cake, confetti | party hat |

- **Hat:** she wears the event hat only when she has no hat accessory on.
- **Gift:** on the big day, between 8:00 and 22:00, she greets you once per
  event and year with golden kibble (30–80). The gift is saved in NVS
  namespace `events`.
- **Claude:** gets a `festivity` field ("Christmas season", "today is YOUR
  birthday: you turn 2"…).
- **Watch face:** shows the event's name on the big day.
- **Turn off:** panel → *Eventi stagionali*.

## Motion sensor

M5Unified probes the internal I²C bus at boot (BMI270, LSM6DS3TR-C, MPU6886…).
`status` and `imu` print what was found. If no sensor is found, the motion
features hide themselves:

- the motion games use touch instead (the finger's offset from the centre acts
  as the tilt; for the frisbee, hold and release);
- *Pepita dice* is locked;
- *Passeggiata* is the usual virtual walk.

`src/motion.cpp` runs in the UI task. Between frames it samples the sensor
about every 10 ms, so there is no second task on the I²C bus that the touch
and the power chip also use.

- **Tilt:** gravity low-passed over 90 ms, slower during jolts so a knock does
  not move it. Games take the pose you hold when they start as "level".
- **Gestures:**
  - **Shake:** 3 jolts over 0.9 g within a second.
  - **Snap:** a gyro burst over 260 °/s around the y/z axes. Its peak sets the
    strength, 0–1.
  - **Twist:** the forearm axis one way and back within 0.7 s.
  - **Double tap:** two jerks over 0.45 g, 110–500 ms apart, with the watch
    otherwise still.
  - **Rocking:** 6 regular half-swings (0.3–1.8 s each) with no steps.
  - **Face down:** screen down and still for 1.2 s.
  - **Raise:** the screen turns up after hanging, then stops.
- **Steps:** peaks of the band-passed acceleration magnitude, 0.28–1.8 s
  apart. Only a regular rhythm counts: the first 6 steps are confirmed
  together, shakes are ignored. Today and yesterday are kept in NVS namespace
  `motion`, saved every 250 steps or 10 minutes.

**Axis check:** the sensor can be mounted rotated. Type `imu` on the serial
console and tilt the watch:

- right side down must make `x` go **+**;
- bottom edge (6 o'clock) down must make `y` go **+**.

If it doesn't, `imu axes N` fixes it (bit0 swaps x/y, bit1 −x, bit2 −y,
bit3 −z). It is saved.

## MJPEG clips (optional)

Clips in `data/clips/<mood>.mjpeg` (`idle happy curious hungry sleepy alert`)
replace the pixel-art dog for that mood on the home screen
(`pio run -t uploadfs`). Convert a video to a 320×320, 12 fps clip on black:

```bash
ffmpeg -i input.mp4 -an \
  -vf "fps=12,scale=320:320:force_original_aspect_ratio=decrease:flags=lanczos,pad=320:320:(ow-iw)/2:(oh-ih)/2:color=black,format=yuvj420p" \
  -c:v mjpeg -q:v 7 -f mjpeg data/clips/happy.mjpeg
```

Keep frames under 96 KB (`-q:v` 5–10). `uploadfs` overwrites the LittleFS
partition, which also holds the diary: download it from the panel first if you
care about it.

## Serial console and debug checklist

Type `help` for all commands. Useful for testing without waiting:
`say <text>` (talk without the microphone), `walk`, `bath`, `ask walk`,
`stats 90 10 10 10`, `xp 500` (grow up, unlock accessories), `mood sleepy`,
`morning`, `forget`.

New in 3.0: `coins <n>`, `sick` (fall ill at the next minute), `vet`, `gift`,
`welcome`, `trick <sit|paw|roll|jump|bark|spin|dead>`, `note <text>`,
`todo <text>`, `shop latte, uova`, `remind <minutes> <text>`, `list`,
`notify <text>`, `weather`, `cal`, `briefing`.

New in 3.2: `relax <rain|waves|noise|fire|lullaby|breath|stop>` and
`event <xmas|newyear|valentine|easter|halloween|bday|owner|off> [peak]`. Add
`peak` to simulate the big day, including the greeting and the gift (once a
year).

New in 3.3: `imu [axes N]`, `gesture <shake|flick|tap|rock|down|up|raise|twist>`
(inject a gesture, also without a sensor) and `steps <n>` (add steps, e.g. during
a walk).

### Voice commands handled on the watch

| Say | Result |
|---|---|
| "Pepita!" | she barks and comes to you |
| "seduta", "zampa", "rotola", "salta", "abbaia", "gira", "fai il morto" | tricks (+bond, XP) |
| "prendi nota …", "annota …", "ricordati che …" | Note |
| "aggiungi latte, uova e pane alla lista della spesa", "compra il caffè" | Spesa (one item each) |
| "devo …", "aggiungi … alle cose da fare" | Da fare |
| "ricordami alle 18 di …", "tra 20 minuti …", "domani alle 8 e mezza …" | Promemoria |
| "metti la pioggia", "fammi sentire le onde", "accendi il camino", "suona una ninna nanna", "facciamo un esercizio di respiro", "rumore rosa" | Relax sound |
| "basta suoni", "spegni la musica" | stop the relax sound |

Everything else goes to Claude (questions, chat). English equivalents ("take a
note", "remind me at 6 pm to…", "add milk to the shopping list") work as well.

1. **`status`** prints firmware, PSRAM, Wi-Fi, web panel URL, clock (day/night),
   masked keys, calls/errors, pet level/stage/memories, stacks and fps.
2. **PSRAM:** `PSRAM : OK, 8192 KB`. `MISSING` → `memory_type = qio_opi` not
   applied (voice and sprite mode then unavailable).
3. **Wi-Fi:** `[ai] wifi up: 192.168.x.x` then `[clock] NTP time ... (RTC
   updated)` and `[web] panel: http://caviebuddy.local`.
4. **Claude:** `feed` → `[claude] FEED 200 in 900 ms ... wish=none: Gnam...`.
   `HTTP 401 ... -> check the Anthropic API key` = wrong key (fix it in the
   panel or with `key sk-ant-...`). 429/529 → back-off, offline replies.
5. **TLS:** always verified against ESP-IDF's CA bundle (`esp_http_client`,
   no more `setSocketOption ... errno 9` messages). A certificate problem
   appears as `transport (connect/TLS): ESP_ERR_HTTP_CONNECT`.
6. **Voice:** hold A. `[voice] 2400 ms audio -> "ciao pepita" (700 ms)`.
   `Microfono non disponibile` on screen = the board has no mic enabled in
   M5Unified; `STT HTTP 401` = wrong Deepgram key. `say ciao` tests the rest.
7. **Day/night:** set the night window in the panel to include the current time
   → the dog moves to the cushion, the screen goes dim; `Clock : 23:10 (night)`.
8. **Black screen:** USB-CDC drops prints before the monitor attaches; type
   `status` (board id `30` = StopWatch, frame count, fps). If the **CavieBuddy
   splash** stays, the panel works but the UI task doesn't render; if not even
   the splash appears, it's the panel / board detection. `screen` = colour
   bars for 4 s, `render sprite|direct` switches the drawing mode.

## Notes

- Stats: hunger 0 = full (shown as *Sazietà*, full bar = good), happiness,
  energy, hygiene. Five hearts = average wellbeing.
- Decay once per minute, much slower at night. State saved to NVS every 5 min.
- The diary (`/diary.jsonl`, 256 KB rotated) and stats history (`/stats.csv`,
  sampled every 15 min) live on LittleFS.
- Limits, honestly: phone notifications use HTTP, not Bluetooth (BLE ANCS
  would only work with iPhones and needs pairing; HTTP works with both
  platforms). Voice is push-to-talk, not always-on: the codec is shared with
  the speaker and an always-listening mic would drain the battery. iCal
  recurrences are simplified (daily/weekly/monthly/yearly, plus `EXDATE` and
  `RECURRENCE-ID` exceptions); seasons assume the northern hemisphere.
- 3.2 has not been measured on the watch yet:
  - **Frame rate.** `status` prints the fps. The first time a page shows
    Pepita at a new size, building the resampled copies can make one frame
    stutter. If the realistic avatar is too slow, the panel setting *Aspetto
    di Pepita → Pixel art* restores the old renderer.
  - **Relax sounds.** They were checked only as WAV renders on a PC (levels,
    no clipping). How loud they are on the little speaker still has to be
    heard.
- 3.3 has not been tried on the watch yet:
  - **The motion sensor itself.** M5Unified's board table has no StopWatch-specific
    entry for the IMU: it probes the usual chips on the internal bus. Check
    `status` / `imu`, and the axis signs as described above.
  - **Thresholds.** Gesture and step thresholds were tuned on simulated
    signals, not on a wrist. If shakes or steps are missed or over-counted,
    the constants are at the top of each detector in `src/motion.cpp`.
- Do not disturb mutes the reminders and alarms as well. They are kept and
  shown when you turn the watch up.
- Relax sounds play even when the chimes are muted (B hold), because you
  started them on purpose. Muting stops them for a moment, and the next block
  starts them again.
- 3.0 adds new NVS keys; a 2.x pet is migrated automatically (bond starts at 40).
- Cost: a Claude call is about 600 input / 80 output tokens on Haiku 5.5, plus
  ~3 automatic check-ins per hour in daytime: a few cents per month.
