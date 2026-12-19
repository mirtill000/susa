"""Short loop showing what a puppet-animated avatar looks like (breathing, ears, blink)."""
import math, os
import numpy as np
import render as R
from PIL import Image
frames = []
bg = R.bg_gradient((25, 25, 40), (8, 8, 14))
n = 12
for i in range(n):
    t = i / n * 2 * math.pi
    cv = R.Canvas(bg)
    mood = "sleepy" if i in (7,) else "neutral"
    R.draw_dog(cv, 233, 200 + 3 * math.sin(t), 1.45, style="painted", mood=mood,
               light=(-0.5, -0.8, 0.8), amb=0.42, rim=R.C(80, 90, 140), ear_lift=0.08 * math.sin(t))
    frames.append(R.to_device(cv.rgb).resize((300, 300), Image.LANCZOS))
    print("frame", i, flush=True)
frames[0].save(os.path.join(R.OUT, "anim_respiro.gif"), save_all=True, append_images=frames[1:],
               duration=110, loop=0)
