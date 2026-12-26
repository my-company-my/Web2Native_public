# Compara un PNG de tests/scene con Chromium. Uso: scene_vs_chromium.py nombre=imagen.png …
import sys, os
import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright
here = os.path.dirname(os.path.abspath(__file__))
with sync_playwright() as p:
    b = p.chromium.launch(); g = b.new_page(viewport={"width": 400, "height": 400}); g.goto("file://" + here + "/scene/index.html"); g.wait_for_function("document.title=='listo'"); g.locator("canvas").screenshot(path="/tmp/scene_chromium.png")
a = np.asarray(Image.open("/tmp/scene_chromium.png").convert("RGB")).astype(int); tiles = [Image.fromarray(a.astype("uint8"))]
for s in sys.argv[1:]:
    n, f = s.split("=", 1); i = Image.open(f).convert("RGBA"); bg = Image.new("RGBA", i.size, "white"); bg.alpha_composite(i); i = bg.convert("RGB").crop((0, 0, i.width * 400 // max(400, i.width), i.height * 400 // max(400, i.height))) if i.width == 400 else bg.convert("RGB"); tiles.append(i); d = np.abs(np.asarray(i).astype(int) - a).max(2)
    print(f"{n}: diferencia media {d.mean():.2f}/255; por celda: " + " ".join(f"{d[y:y+100, x:x+100].mean():.1f}" for y in range(0, 400, 100) for x in range(0, 400, 100)))
o = Image.new("RGB", (410 * len(tiles), 400), "magenta"); [o.paste(t, (410 * k, 0)) for k, t in enumerate(tiles)]; o.save("/tmp/scene_all.png")
