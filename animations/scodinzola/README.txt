CavieBuddy 3.3 — Pepita Wag (centered) asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_wag_4x2.png: 1024x512 RGBA
- spritesheets/pepita_wag_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("wag")
Initial playback: 8 FPS, loop.
Each frame is centered on a fixed 256x256 transparent canvas.
Use a fixed destination rectangle and do not auto-crop frames at runtime.
Verify alpha edges and centering on the 466x466 AMOLED display.
