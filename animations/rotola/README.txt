CavieBuddy 3.3 — Pepita Roll asset pack

Contents:
- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_roll_4x2.png: 1024x512 RGBA
- spritesheets/pepita_roll_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("roll")
Initial playback: 8 FPS, one-shot.
Each frame is centered on a fixed 256x256 transparent canvas.
Use a fixed destination rectangle; do not auto-crop at runtime.
At completion, return to sit or breathe.
Check transparency and animation timing on the 466x466 AMOLED.
