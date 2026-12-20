CavieBuddy 3.3 — Pepita Ball Play asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_ballplay_4x2.png: 1024x512 RGBA
- spritesheets/pepita_ballplay_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("ballplay")
Initial playback: 8 FPS, loop while the play interaction is active.
The red ball is included in each frame. Keep sprite anchor and scale fixed.
Verify alpha edges and frame alignment on the 466x466 AMOLED display.
