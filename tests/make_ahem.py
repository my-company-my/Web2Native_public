# Fuente de prueba: cada carácter mide 1em (ascenso .8, descenso .2), como la fuente Ahem de los tests del W3C.
import sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
fb = FontBuilder(1000, isTTF=True); chars = [c for c in range(32, 0x250)] + [0x2022, 0x25E6, 0x25AA]
names = ['.notdef'] + ['u%04X' % c for c in chars]; fb.setupGlyphOrder(names); fb.setupCharacterMap({c: 'u%04X' % c for c in chars})
p = TTGlyphPen(None); p.moveTo((0, -200)); p.lineTo((0, 800)); p.lineTo((1000, 800)); p.lineTo((1000, -200)); p.closePath(); box = p.glyph(); empty = TTGlyphPen(None).glyph()
fb.setupGlyf({n: empty if n == 'u0020' else box for n in names}); fb.setupHorizontalMetrics({n: (1000, 0) for n in names}); fb.setupHorizontalHeader(ascent=800, descent=-200)
fb.setupNameTable({'familyName': 'W2NTest', 'styleName': 'Regular'}); fb.setupOS2(sTypoAscender=800, sTypoDescender=-200, sTypoLineGap=0, usWinAscent=800, usWinDescent=200); fb.setupPost(); fb.save(sys.argv[1])
