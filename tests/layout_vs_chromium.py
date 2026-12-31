#!/usr/bin/env python3
"""Compara el layout de Web2Native con Chromium. Uso: layout_vs_chromium.py <w2n> [casos_aleatorios] [semilla]"""
import json, os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from playwright.sync_api import sync_playwright
FLOATS = bool(os.environ.get('FLOATS')); DEPTH = int(os.environ.get('DEPTH', 3)); W2N = os.path.abspath(sys.argv[1]); N = int(sys.argv[2]) if len(sys.argv) > 2 else 200; SEED = int(sys.argv[3]) if len(sys.argv) > 3 else 1
HERE = os.path.dirname(os.path.abspath(__file__)); TMP = tempfile.mkdtemp(); W, H = 800, 600
subprocess.run([sys.executable, os.path.join(HERE, 'make_ahem.py'), TMP + '/t.ttf'], check=True)
HEAD = '<!doctype html><meta charset=utf-8><style>@font-face{font-family:W2NTest;src:url(t.ttf)}*{margin:0;padding:0}html{font:16px W2NTest}body{font:16px W2NTest;line-height:normal}td,th{font-weight:400;text-align:left;vertical-align:baseline}table{appearance:none;border-spacing:0}button{appearance:none;font:inherit;border:0}%s</style><body data-t=body>%s'
from cases import CASES

class Rnd:
    def __init__(s, seed): s.r = random.Random(seed); s.n = 0
    def pick(s, *a): return s.r.choice(a)
    def ch(s, p): return s.r.random() < p
    def px(s, a, b): return '%dpx' % s.r.randint(a, b)
    def text(s): return ' '.join('x' * s.r.randint(1, 6) for _ in range(s.r.randint(1, 5)))
    def common(s, parent):
        c = []
        if s.ch(.35): c.append('width:' + s.pick(s.px(20, 300), '%d%%' % s.r.randint(10, 100)))
        if s.ch(.25): c.append('height:' + s.px(10, 160))
        if s.ch(.15): c.append('min-width:' + s.px(20, 200))
        if s.ch(.15): c.append('max-width:' + s.px(40, 300))
        if s.ch(.1): c.append('min-height:' + s.px(10, 90))
        if s.ch(.1): c.append('max-height:' + s.px(20, 120))
        if s.ch(.35): c.append('padding:' + s.px(1, 16) + ' ' + s.px(0, 20))
        if s.ch(.35): c.append('margin:' + s.px(0, 20) + ' ' + s.pick(s.px(0, 20), 'auto'))
        if s.ch(.2): c.append('border:%dpx solid' % s.r.randint(1, 6))
        if s.ch(.4): c.append('box-sizing:border-box')
        if s.ch(.08): c.append('overflow:hidden')
        if s.ch(.08): c.append('position:relative;left:%dpx;top:%dpx' % (s.r.randint(-9, 9), s.r.randint(-9, 9)))
        if FLOATS and parent == 'block' and s.ch(.3): c.append('float:' + s.pick('left', 'right'))
        if FLOATS and parent == 'block' and s.ch(.12): c.append('clear:' + s.pick('left', 'right', 'both'))
        if parent == 'flex':
            if s.ch(.4): c.append('flex:' + s.pick('1', '2', '0 1 auto', '1 1 100px', 'none', '1 0 0', '3 2 50px'))
            if s.ch(.15): c.append('align-self:' + s.pick('flex-start', 'center', 'flex-end', 'stretch', 'baseline'))
            if s.ch(.1): c.append('order:%d' % s.r.randint(-1, 2))
        if parent == 'grid':
            if s.ch(.2): c.append('grid-column:span %d' % s.r.randint(1, 2))
            if s.ch(.12): c.append('grid-row:span 2')
            if s.ch(.15): c.append('justify-self:' + s.pick('start', 'center', 'end')); 
            if s.ch(.15): c.append('align-self:' + s.pick('start', 'center', 'end'))
        return c
    def el(s, d, parent, probe=True):
        s.n += 1; t = 'e%d' % s.n; c = s.common(parent); k = s.pick('block', 'flex', 'grid', 'text', 'text') if d > 0 else 'text'; kids = ''; tag = 'div'
        if k == 'text': kids = s.text() if s.ch(.9) else ''; c += ['text-align:' + s.pick('center', 'right')] if s.ch(.15) else []; c += ['line-height:' + s.pick('1.5', '20px', '1.2')] if s.ch(.2) else []
        else:
            n = s.r.randint(1, 5)
            if k == 'flex':
                c.append('display:flex;flex-direction:' + s.pick('row', 'row', 'column', 'row-reverse', 'column-reverse'))
                if s.ch(.35): c.append('flex-wrap:' + s.pick('wrap', 'wrap', 'wrap-reverse'))
                if s.ch(.5): c.append('justify-content:' + s.pick('center', 'flex-end', 'space-between', 'space-around', 'space-evenly'))
                if s.ch(.5): c.append('align-items:' + s.pick('center', 'flex-end', 'flex-start', 'baseline', 'stretch'))
                if s.ch(.2): c.append('align-content:' + s.pick('center', 'flex-end', 'space-between', 'flex-start', 'space-around'))
            if k == 'grid':
                tr = lambda: s.pick('1fr', '2fr', 'auto', s.px(30, 150), 'minmax(40px,1fr)', '25%', 'min-content', 'max-content')
                c.append('display:grid;grid-template-columns:' + s.pick('repeat(3,1fr)', 'repeat(auto-fill,minmax(90px,1fr))', ' '.join(tr() for _ in range(s.r.randint(1, 4)))))
                if s.ch(.2): c.append('grid-template-rows:' + ' '.join(s.pick('auto', s.px(20, 80)) for _ in range(2)))
                if s.ch(.2): c.append('justify-items:' + s.pick('start', 'center', 'end', 'stretch'))
                if s.ch(.2): c.append('align-items:' + s.pick('start', 'center', 'end', 'stretch'))
                if s.ch(.15): c.append('grid-auto-flow:' + s.pick('column', 'dense'))
            if k != 'block' and s.ch(.5): c.append('gap:' + s.px(1, 16))
            kids = ''.join(s.el(d - 1, k) for _ in range(n))
        return '<div data-t=%s style="%s">%s</div>' % (t, ';'.join(c), kids)
def fuzz(i): r = Rnd(SEED * 100003 + i); return ('fuzz%d' % i, '', ''.join(r.el(DEPTH, 'block') for _ in range(2 if DEPTH > 2 else 1)))

cases = CASES + [fuzz(i) for i in range(N)]
for i, (n, css, body) in enumerate(cases): open('%s/%d.html' % (TMP, i), 'w').write(HEAD % (css, body))
def ours(i):
    p = subprocess.run([W2N, 'dump', '%s/%d.html' % (TMP, i), '--size', '%dx%d' % (W, H)], capture_output=True, text=True)
    try: return json.loads(p.stdout)
    except Exception: return {'_error': p.stderr[-300:] + ' rc=%d' % p.returncode}
with ThreadPoolExecutor(4) as ex: mine = list(ex.map(ours, range(len(cases))))
bad = boxes = badboxes = 0; report = []
with sync_playwright() as pw:
    b = pw.chromium.launch(args=['--hide-scrollbars', '--allow-file-access-from-files']); pg = b.new_page(viewport={'width': W, 'height': H})
    for i, (n, css, body) in enumerate(cases):
        pg.goto('file://%s/%d.html' % (TMP, i)); pg.evaluate('document.fonts.ready')
        ref = pg.evaluate("()=>{const o={};for(const e of document.querySelectorAll('[data-t]')){const r=e.getBoundingClientRect();o[e.dataset.t]=e.getClientRects().length?[r.x,r.y,r.width,r.height]:null}return o}")
        m = mine[i]; diffs = []
        for k, v in ref.items():
            boxes += 1; w = m.get(k)
            if (v is None) != (w is None) or (v and max(abs(x - y) for x, y in zip(v, w)) > .6): diffs.append((k, v and [round(x, 1) for x in v], w and [round(x, 1) for x in w]))
        if '_error' in m: diffs.append(('ERROR', '', m['_error']))
        if diffs: bad += 1; badboxes += len(diffs); report.append((n, diffs, i))
    ver = b.version; b.close()
if DEPTH < 3: report.sort(key=lambda r: len(cases[r[2]][2]))
for n, d, i in report[:int(os.environ.get('SHOW', 12))]:
    print('✗ %s (%s/%d.html): %d cajas' % (n, TMP, i, len(d)))
    if DEPTH < 3: print('   ', cases[i][2])
    for k, v, w in d[:4]: print('   ', k, 'chromium', v, 'w2n', w)
print('Chromium %s: %d/%d páginas iguales, %d/%d cajas iguales (tolerancia 0.6 px)' % (ver, len(cases) - bad, len(cases), boxes - badboxes, boxes)); sys.exit(bad > 0)
