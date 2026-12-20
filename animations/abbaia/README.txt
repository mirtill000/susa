CavieBuddy 3.3 — Pepita Bark asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_bark_4x2.png: 1024x512 RGBA
- spritesheets/pepita_bark_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("bark")
Initial playback: 8 FPS, one-shot.
At the end, return to breathe or wag depending on the interaction.
Keep sprite anchor and scale fixed. Verify alpha edges and frame alignment
on the 466x466 AMOLED display.
