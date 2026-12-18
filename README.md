# CavieBuddy: AI virtual pet for the M5Stack StopWatch (C152)

**Pepita** is a pixel-art Cavalier King Charles puppy who lives on the round
466×466 AMOLED of the M5Stack StopWatch (ESP32-S3R8, 8 MB OPI PSRAM, 16 MB
flash). She talks through the **Anthropic Claude Messages API**, grows up as
you look after her, sleeps at night, remembers what you tell her and reminds
you to take care of yourself. When Wi-Fi or Claude are unavailable, a
deterministic offline brain answers instead.

![All screens, rendered by tools/screen_preview](docs/screens.png)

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
| **9 · Phone setup** | First boot (or *Configura* in the menu): Wi-Fi access point with QR code + password on the screen, a captive page for Wi-Fi, keys, name, language, gender, night window, reminders |
| **10 · OTA + diary** | `http://caviebuddy.local` (user `admin`): stats, chart of the last days, diary of every reply, memories, settings, firmware upload. `pio run -e ota -t upload` works too |

Italian accented letters (à è é ì ò ù) are drawn correctly although the GFX
fonts are ASCII-only (`src/ui_text.cpp` adds the accent strokes).

## Project layout

```
platformio.ini            ESP32-S3, 16 MB flash, OPI PSRAM, USB-CDC, libs, env:ota
partitions_custom.csv     nvs | otadata | app0 3.5 MB | app1 3.5 MB | LittleFS 8.9 MB | coredump
include/config.h          every default (model, timings, night window, layout...)
include/secrets.h.example optional compile-time defaults (git-ignored secrets.h)
src/
  main.cpp                setup, UI task (core 1), input, serial console
  ui_renderer.*           all screens (home, scenes, pages, menu, notices, games, setup)
  pet_art.* sprite_data.h pixel-art dog, expressions, accessories, crown, icons
  ui_text.*               UTF-8 text with Italian accents, round word-wrap
  pet_state.*             stats, XP/levels, memory, wishes, notices, offline brain, NVS
  ai_task.*               AI task (core 0): Wi-Fi, NTP, Claude, voice, diary
  claude_client.*         Messages API request/response (structured JSON output)
  voice.*                 push-to-talk recording (PSRAM) + speech-to-text upload
  net_http.*              HTTPS POST on ESP-IDF esp_http_client (verified TLS)
  companion.*             day/night transitions, reminders, needs -> questions, Pomodoro
  games.*                 mini-game logic
  clock_service.*         RTC restore, NTP sync, day parts, night window
  diary.*                 /diary.jsonl and /stats.csv on LittleFS (rotated)
  web_portal.*            captive setup portal, web panel, web OTA, ArduinoOTA, mDNS
  settings.*              user settings in NVS ("cfg")
  audio_sfx.*             non-blocking chimes on M5.Speaker
  mjpeg_player.*          optional MJPEG clips from LittleFS
tools/screen_preview/     renders all screens to PNG on a PC (real UI code)
tools/preview_sprites.py  renders sprite_data.h to PNG
```

## Architecture

| Task | Core | Job |
|---|---|---|
| `ui` (prio 2, 16 KB) | 1 | Buttons/touch, pet clock, reminders, Pomodoro, mini-games, microphone, ~30 fps rendering, sounds |
| `ai` (prio 1, 16 KB) | 0 | Event queue, Wi-Fi, NTP, Claude and speech-to-text HTTPS, offline fallback, diary, NVS writes |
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
 "remember":"", "wish":"none|play|walk|food|bath|sleep"}
```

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

The partition table changed in 2.0 (two app slots for OTA): the first flash of
2.0 must be done over USB. NVS (pet, settings) is kept.

Build-tested with the pioarduino platform 54.03.20 (Arduino-ESP32 3.2.0, IDF
5.4), M5Unified/M5GFX 0.3.1, ArduinoJson 7.4.2, JPEGDEC 1.8.5: 59 KB static
RAM, 1.76 MB image (of 3.5 MB per slot). M5Unified/M5GFX ≥ 0.3.1 are required
for the StopWatch.

## Controls

| Input | Action |
|---|---|
| **A** click | next page: Home → Stato e bisogni → Memoria → Pomodoro → Crescita e stile |
| **A** hold | push-to-talk: speak, release to send (max 6 s) |
| **B** click | action menu: Pappa, Gioco, Passeggiata, Bagnetto, Coccole, Acchiappa, Riflessi, Configura |
| **B** hold | mute / unmute |
| Notifications | **B** or ✓ = yes, **A** or ✗ = no (or tap) |
| Swipe left/right | change page |
| Tap the dog | cuddles |
| Pomodoro page | tap to start/stop |
| Style page | arrows = choose accessory, tap the dog = wear it (if unlocked) |
| Power button click | back to Home / quit a game |

The screen dims after 45 s (very dim at night); the first touch only wakes it.

## Screen previews on a PC

```bash
sudo apt install libsdl2-dev   # macOS: brew install sdl2
pip install pillow
tools/screen_preview/build.sh  # -> tools/screen_preview/shots/*.png, docs/screens.png
```

It compiles the real `ui_renderer.cpp` / `pet_art.cpp` / `ui_text.cpp` against
M5GFX's desktop backend and renders 25 scenes (`preview.cpp`). Edit the pixel
art in `src/sprite_data.h` and check it in seconds.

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
- Cost: a Claude call is about 600 input / 80 output tokens on Haiku 5.5, plus
  ~3 automatic check-ins per hour in daytime: a few cents per month.
