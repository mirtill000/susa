CavieBuddy 3.3 — Pepita Breathe Slow asset pack

Contents:
- individual/: 12 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_breathe_4x3.png: 1024x768 RGBA
- spritesheets/pepita_breathe_12x1.png: 3072x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("breathe")
Playback: 4 FPS (250 ms per frame), looping.
One cycle lasts approximately 3 seconds.
For a calmer effect, consider a 300 ms frame duration (about 3.6 seconds per cycle).

Every frame is centered on a fixed 256x256 transparent canvas.
Use a fixed destination rectangle; do not auto-crop at runtime.
Preserve alpha. Verify frame alignment and smoothness on the 466x466 AMOLED.
