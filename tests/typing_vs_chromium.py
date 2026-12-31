#!/usr/bin/env python3
"""Compara la edición de contenteditable con Chromium: las mismas teclas deben dar el mismo HTML. Uso: typing_vs_chromium.py <typing>
Para una vista real: --casos <archivo> escribe los casos (html, tabulador, teclas) y --salida <archivo> compara una línea de HTML por caso."""
import subprocess, sys
from playwright.sync_api import sync_playwright
C = [("hola", ["{back}", "x"]), ("", ["hola", "{enter}", "dos"]), ("", ["a", "{enter}", "{enter}", "b"]), ("uno dos", ["{sel:3}", "tres"]), ("a ", ["b"]), ("", ["a b  c "]), ("<p>ab</p>", ["{left}", "{enter}", "x"]), ("<p>ab</p><p>cd</p>", ["{home}", "{back}"]), ("<p>ab</p><p>cd</p>", ["{sel:4}", "{back}"]), ("<p>ab</p><p>cd</p>", ["{sel:4}", "x"]),
     ("<ul><li>a</li></ul>", ["{enter}", "b", "{enter}", "c"]), ("<ul><li>a</li></ul>", ["{enter}", "{enter}", "x"]), ("a<b>bc</b>", ["d"]), ("a<b>bc</b>d", ["{left}", "x"]), ("<b>ab</b>", ["{enter}", "c"]), ("ab", ["{left}", "{enter}"]), ("ab<br>cd", ["x", "{home}", "y"]), ("ab<br>cd", ["{home}", "{back}"]), ("ñandú 🐈", ["{back}" if 0 else "é", "{left}", "ü"]), ("<h1>T</h1>", ["{enter}", "p"]), ("<div>ab</div>", ["{back}", "{back}"]), ("<div>ab</div>", ["{back}", "{back}", "z"]), ("ab", ["{back}", "{back}", "z"]), ("uno dos", ["{home}", "{del}", "U"]), ("<div>a</div><div>b</div>", ["{left}", "{left}", "{del}"]), ("<p>a</p>b", ["{home}", "{back}"]), ("<p>a <i>b</i> c</p>", ["{sel:3}", "{back}"]), ("<blockquote>ab</blockquote>", ["{enter}", "c"]), ("<ol><li>uno</li><li>dos</li></ol>", ["{home}", "{back}"]), ("<pre>ab</pre>", ["{enter}", "c"]), ("<h1>a</h1>", ["{back}"]), ("<ul><li>a</li></ul>", ["{back}"]), ("<ol><li>uno</li><li>dos</li></ol>", ["{sel:3}", "{back}"]), ("<ul><li>uno</li></ul>", ["{home}", "{back}"]), ("<p>uno dos</p>", ["{sel:4}", "{enter}", "z"]), ("<p>ab</p>", ["{enter}", "{back}", "c"]), ("a<br>", ["b"]), ("a <b>b</b> c", ["{home}", "x "]), ("<div>a</div><div>b</div><div>c</div>", ["{sel:4}", "x"]), ("<p>a</p><ul><li>b</li></ul>", ["{home}", "{back}"]), ("<p>a<i>b</i></p>", ["{enter}", "c"]), ("", ["{enter}", "a"]), ("ab", ["{home}", "{enter}", "x"]), ("<div>a</div>", ["{home}", "{enter}", "x"])]
if sys.argv[1] == "--casos": open(sys.argv[2], "w").write("\n".join(h + "\t" + "\x01".join(k) for h, k in C)); sys.exit()
OUT = open(sys.argv[2]).read().split("\n") if sys.argv[1] == "--salida" else None
bad = 0; plain = lambda s: s.replace("\u00a0", "&nbsp;")
with sync_playwright() as p:
    b = p.chromium.launch(); g = b.new_page(viewport={"width": 400, "height": 300})
    for h, keys in C:
        doc = f"<!doctype html><meta charset=utf-8><body><div contenteditable>{h}</div>"; g.set_content(doc); g.evaluate("(()=>{const E=document.querySelector('[contenteditable]');E.focus();const r=getSelection();r.selectAllChildren(E);r.collapseToEnd()})()")
        for k in keys:
            m = {"{enter}": "Enter", "{back}": "Backspace", "{del}": "Delete", "{left}": "ArrowLeft", "{right}": "ArrowRight", "{home}": "Home", "{end}": "End"}.get(k)
            if m: g.keyboard.press(m)
            elif k.startswith("{sel:"):
                for _ in range(int(k[5:-1])): g.keyboard.press("Shift+ArrowLeft")
            else: g.keyboard.type(k)
        want = plain(g.evaluate("document.querySelector('[contenteditable]').innerHTML")); r = None if OUT else subprocess.run([sys.argv[1], doc, *keys], capture_output=True, text=True); got = plain(OUT[C.index((h, keys))] if OUT else r.stdout.split("\n")[0])
        if want != got: bad += 1; print(f"✗ {h!r} {keys}\n   w2n {got}\n   chr {want} {r.stderr[:300] if r else ""}")
print(f"{len(C) - bad} de {len(C)} iguales")
