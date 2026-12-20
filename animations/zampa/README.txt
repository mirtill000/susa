CavieBuddy 3.3 — Pepita Give Paw asset pack

- individual/: 8 transparent PNG frames, 256x256 RGBA
- spritesheets/pepita_givepaw_4x2.png: 1024x512 RGBA
- spritesheets/pepita_givepaw_8x1.png: 2048x256 RGBA
- manifest.json: frame order and animation metadata

Suggested integration:
setAnimation("givepaw")
Initial playback: 8 FPS, one-shot.
Sequence: attentive sit, raise paw, extend paw, hold, retract, return to sit.
Keep sprite anchor and scale fixed. Verify alpha edges and frame alignment
on the 466x466 AMOLED display.
