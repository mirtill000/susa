# Susa: AI virtual pet for the M5Stack StopWatch (C152)

A small "Tamagotchi" that runs on the round 466×466 AMOLED of the M5Stack
StopWatch (ESP32-S3R8, 8 MB OPI PSRAM, 16 MB flash). Its reactions come from
the **Anthropic Claude Messages API**. When Wi-Fi is down, Claude is rate-limited
or it times out, a deterministic offline brain answers instead.

```
susa/
├── platformio.ini            ESP32-S3, 16 MB flash, OPI PSRAM, USB-CDC, libs
├── partitions_custom.csv     nvs | app0 4 MB | littlefs 11 MB | coredump
├── include/
│   ├── config.h              every tunable (model, timings, layout, game rules)
│   └── secrets.h.example     copy to secrets.h (git-ignored)
├── data/clips/               optional <mood>.mjpeg clips -> LittleFS /clips
└── src/
    ├── main.cpp              setup, UI task (core 1), input, serial console
    ├── ai_task.h/.cpp        AI task (core 0): queue, Wi-Fi, Claude, NVS
    ├── claude_client.h/.cpp  HTTPS POST /v1/messages, strict-JSON parsing
    ├── pet_state.h/.cpp      PetState + mutex store, decay, offline fallback
    ├── ui_renderer.h/.cpp    procedural face, bezel arcs, round text layout
    ├── mjpeg_player.h/.cpp   JPEGDEC + LittleFS MJPEG clip player
    └── audio_sfx.h/.cpp      non-blocking chimes on M5.Speaker (ES8311)
```

## Architecture

| Task | Core | Job |
|---|---|---|
| `ui` (prio 2, 12 KB) | 1 | `M5.update()`, buttons and touch, game clock/decay, 30 fps render into a 434 KB PSRAM sprite, sound sequencer |
| `ai` (prio 1, **16 KB**) | 0 | Event queue (`FEED`, `PLAY`, `PET`, `CHECK_IN`, `BUTTON_PRESS`), Wi-Fi STA, Claude HTTPS, offline fallback, NVS writes |
| `loop()` | 1 | USB serial console |

The tasks share only `gPet` (a `PetStore` guarded by a FreeRTOS mutex) and a
queue. The UI copies a snapshot under the lock and renders without holding it,
so a 20 s network timeout never freezes the face. Flash writes (NVS) also
happen on core 0.

**Claude request.** The client sends the compact system prompt, the last 2
turns (`CLAUDE_HISTORY_TURNS`) and the current state as JSON. It sets
`max_tokens: 180`, `thinking: disabled`, `effort: low`, and a `json_schema`
structured output. The model has to reply with exactly:

```json
{"reply":"...","mood":"happy|curious|sleepy|hungry|alert","delta_hunger":0,"delta_happiness":0,"delta_energy":0}
```

The client takes the first `text` block (`content[0].text` in practice) and
strips any code fences. It clamps the deltas to ±25 and maps 401, 429, 529,
5xx, timeouts and `refusal` to the offline brain. After a 429/529 it backs off
for the time in `retry-after`.

**Changing the model:** edit `CLAUDE_MODEL` in `include/config.h` (default
`claude-haiku-5-5`, the current fast Haiku). The notes next to it list the flags
other models need. For example, `claude-haiku-4-5` needs `CLAUDE_EFFORT ""`.
Opus models can't disable thinking, so they need `CLAUDE_DISABLE_THINKING 0`
and a bigger `CLAUDE_MAX_TOKENS`.

## Setup and flashing

```bash
pip install platformio                 # or use the VS Code PlatformIO IDE
cp include/secrets.h.example include/secrets.h   # fill in Wi-Fi + API key
pio run                                # build
pio run -t upload                      # flash firmware (USB-C)
pio run -t uploadfs                    # flash data/ -> LittleFS (clips, optional)
pio device monitor                     # serial console @115200
```

Get an API key at <https://platform.claude.com/> (Settings → API keys).
Instead of putting credentials in `secrets.h`, you can flash with empty values
and set them over USB. These values are stored in NVS and take precedence:

```
wifi MySSID MyPassword
key sk-ant-api03-...
```

`platformio.ini` uses the **pioarduino** espressif32 platform, which provides
Arduino-ESP32 3.x on IDF 5.4. The firmware was build-tested with platform
54.03.20 (Arduino core 3.2.0), M5Unified/M5GFX 0.3.1, ArduinoJson 7.4.2 and
JPEGDEC 1.8.5. It uses about 52 KB of static RAM and a 1.5 MB image.

If the board doesn't enumerate for upload, hold the side button while plugging
in USB (ROM download mode). The board needs **M5Unified/M5GFX ≥ 0.3.1**, the
first versions that auto-detect the StopWatch's CO5300 panel, ES8311 codec,
buttons and touch.

### Controls

| Input | Action |
|---|---|
| BtnA click / hold | FEED / CHECK_IN |
| BtnB click / hold | PLAY / mute toggle |
| Tap centre / left / right / top / bottom | PET / FEED / PLAY / CHECK_IN / poke |

The screen dims after 45 s. The first input after that only wakes it.

## MJPEG clips (optional)

Put clips in **`data/clips/<mood>.mjpeg`** in the project folder, with
`<mood>` one of `idle happy curious hungry sleepy alert`. Then run
`pio run -t uploadfs`. On the device they're at `/clips/<mood>.mjpeg`, and the UI
plays them in place of the vector face for that mood. Moods without a clip keep
the procedural face. The bezel arcs and text are always drawn on top.

Convert any MP4 or GIF to a 320×320, 12 fps clip on a black background:

```bash
ffmpeg -i input.mp4 -an \
  -vf "fps=12,scale=320:320:force_original_aspect_ratio=decrease:flags=lanczos,pad=320:320:(ow-iw)/2:(oh-ih)/2:color=black,format=yuvj420p" \
  -c:v mjpeg -q:v 7 -f mjpeg data/clips/happy.mjpeg
```

For GIFs with transparency, flatten them onto black first: add
`-filter_complex "color=black:s=320x320[bg];[bg][0:v]overlay=shortest=1"`, or
use the `-vf` chain above on an input already composited on black. Use
`scale=240:240`/`pad=240:240` for 240×240 clips. Keep each frame under 96 KB
(`-q:v` 5–10). Clips play in a loop.

## Serial debug checklist

Open `pio device monitor` and type `status`.

1. **PSRAM:** the boot line shows `PSRAM OK (8192 KB)`, and `status` shows
   `PSRAM : OK`. You should also see `[ui] 466x466 sprite in PSRAM`.
   `MISSING` means `board_build.arduino.memory_type = qio_opi` isn't applied.
   The UI then falls back to direct drawing, which flickers.
2. **Wi-Fi:** `[ai] wifi up: 192.168.x.x RSSI -55 dBm`. Only 2.4 GHz networks
   work.
3. **x-api-key:** the boot log and `status` show
   `API key : sk-ant-...ABCD (108 chars)`. The key is always masked.
   `HTTP 401 authentication_error ... -> check x-api-key` means the key is wrong
   or revoked. Fix it with `key sk-ant-...`.
4. **HTTP 200 from Claude:** type `feed`. You should get
   `[claude] HTTP 200 in 900 ms (in 410 / out 60 tok) mood=happy dH=-20 ...`.
   `FAILED (rate-limited) ... HTTP 429` is followed by
   `backing off for N s`, and the pet answers offline in the meantime. The
   network dot turns amber.
5. **TLS:** requests go through ESP-IDF `esp_http_client` and are always
   verified against the built-in root CA bundle. `status` prints
   `TLS : verified, ESP-IDF certificate bundle`. To pin one root CA, define
   `ANTHROPIC_ROOT_CA_PEM` in `secrets.h`. A certificate problem shows up as
   `transport (connect/TLS): ESP_ERR_HTTP_CONNECT` plus an `esp-tls` line.
6. **Mood switch:** type `mood sleepy`, then `mood alert`, `mood curious` and
   so on. The face, accents and clip should change on the next frame. Use
   `stats 90 10 10` to see the low-stat arcs blink and hear the alert chime.
7. **Offline fallback:** use `wifi nowhere x` (or switch the router off) and
   `poke`. The log shows `offline reaction BUTTON_PRESS (no-wifi)`. Reset with
   `forget`.
8. **Black screen:** with USB-CDC, everything printed before the monitor
   attaches is lost. Type `status` to see the board id (`30` = StopWatch), the
   frame count and the fps. If the **"Susa" splash** stays on screen, the panel
   works but the UI task isn't rendering. If even the splash never appears,
   the panel or board detection is the problem. `screen` shows colour bars for
   4 s. `render sprite` / `render direct` switches the rendering mode
   (`direct` is the default on the StopWatch, where M5GFX already keeps a
   framebuffer).
9. **Stack and fps:** `status` shows the free stack high-water marks.
   `status` also reports the fps.

## Notes

- Hunger is 0 = full, 100 = starving. The orange arc shows *fullness*, so a full
  arc on every stat is good.
- Stats decay once per minute. The pet sleeps (regains energy) when it's sleepy
  and left alone. State is saved to NVS every 5 min (`save` forces a write).
- Cost: each Claude call is about 400 input and 60 output tokens on Haiku 5.5,
  so a full day of active play costs well under a cent.
