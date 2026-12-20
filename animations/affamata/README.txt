CavieBuddy 3.3 — Pepita Hungry asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_hungry_4x2.png: 1024x512 RGBA
- spritesheets/pepita_hungry_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("hungry")
Initial playback: 6 FPS, looping while the hunger state is active.
The food-bowl thought bubble is included in frames 5-8.
Keep sprite anchor and scale fixed. Verify alpha edges and frame alignment
on the 466x466 AMOLED display.
