CavieBuddy 3.3 — Pepita Sit asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_sit_4x2.png: 1024x512 RGBA
- spritesheets/pepita_sit_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("sit")
Initial playback: 6 FPS, one-shot transition then seated idle loop.
Frames 1-4 transition from standing to sitting; frames 5-8 provide a seated pose.
Keep sprite anchor and scale fixed. Verify alpha edges and frame alignment
on the 466x466 AMOLED display.
