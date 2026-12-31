#!/usr/bin/env python3
"""Compara la salida RES de una página en Web2Native (texto en un archivo) con Chromium. Uso: compare.py <salida.txt> <url> [ms]"""
import sys
from playwright.sync_api import sync_playwright
def lines(t):
    i = t.rfind('RES'); return t[i + 3:].split('\n')[0].split('\1') if i >= 0 else []
B = []; ms = int(sys.argv[3]) if len(sys.argv) > 3 else 8000
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required']); g = b.new_page(); g.on('console', lambda m: B.append(m.text) if m.text.startswith('RES') else None); g.goto(sys.argv[2])
    for _ in range(ms // 100):
        if B: break
        g.wait_for_timeout(100)
a, c = lines(open(sys.argv[1], errors='replace').read()), lines(B[0] if B else ''); bad = 0
for x, y in zip(a, c):
    if x != y: bad += 1; print('  w2n     ', x[:600]); print('  chromium', y[:600])
print(f'{len(c) - bad if len(a) == len(c) else "?"}/{len(c)} iguales a Chromium ({len(a)} en Web2Native)'); sys.exit(bad != 0 or len(a) != len(c))
