package com.web2native;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.BitmapShader;
import android.graphics.BlendMode;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.SweepGradient;
import android.graphics.Typeface;
import android.os.Build;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;

/**
 * Canvas 2D, SVG y fondos: ejecuta con android.graphics.Canvas las órdenes que el núcleo agrupa en un búfer.
 * Los códigos coinciden con la clase DroidSurface de jni_backend.cpp.
 */
final class Painter {
    /** false si el Bitmap guarda los bytes como BGRA (pasa en los equipos de pruebas; Android siempre usa RGBA). */
    private static final boolean RGBA; static { Bitmap t = Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888); t.setPixel(0, 0, 0xFFFF0000); ByteBuffer o = ByteBuffer.allocate(4); t.copyPixelsToBuffer(o); RGBA = o.get(0) != 0; }
    static final class Surface { final Bitmap b; final Canvas c; Surface(Bitmap b) { this.b = b; c = new Canvas(b); } }
    private static final BlendMode[] MODES = {BlendMode.SRC_OVER, BlendMode.SRC_IN, BlendMode.SRC_OUT, BlendMode.SRC_ATOP, BlendMode.DST_OVER, BlendMode.DST_IN, BlendMode.DST_OUT, BlendMode.DST_ATOP, BlendMode.PLUS, BlendMode.SRC, BlendMode.XOR, BlendMode.MULTIPLY, BlendMode.SCREEN, BlendMode.OVERLAY, BlendMode.DARKEN, BlendMode.LIGHTEN, BlendMode.COLOR_DODGE, BlendMode.COLOR_BURN, BlendMode.HARD_LIGHT, BlendMode.SOFT_LIGHT, BlendMode.DIFFERENCE, BlendMode.EXCLUSION, BlendMode.HUE, BlendMode.SATURATION, BlendMode.COLOR, BlendMode.LUMINOSITY};
    final Styler st; final HashMap<Integer, Surface> all = new HashMap<>(); private ByteBuffer b; private final Paint p = new Paint(); private final Path path = new Path(); private final float[] q = new float[6]; private Bitmap tmp;
    // estado de la orden actual
    private final Matrix m = new Matrix(); private float alpha, sx, sy, blur; private int blend, shadow; private boolean smooth; private RectF patClip; private final Matrix patM = new Matrix();
    private final HashMap<String, Typeface> faces = new HashMap<>();
    Painter(Styler s) { st = s; }

    private float f() { return b.getFloat(); } private int i() { return b.getInt(); } private boolean z() { return b.get() != 0; }
    private String s() { byte[] r = new byte[i()]; b.get(r); return new String(r, StandardCharsets.UTF_8); }
    private Matrix mat(Matrix o) { float a = f(), B = f(), c = f(), d = f(), e = f(), g = f(); o.setValues(new float[]{a, c, e, B, d, g, 0, 0, 1}); return o; }
    private Path readPath() { path.rewind(); path.setFillType(z() ? Path.FillType.EVEN_ODD : Path.FillType.WINDING); int n = i(); int at = b.position(); b.position(at + n); for (int k = 0; k < n; k++) switch (b.get(at + k)) { case 0: path.moveTo(f(), f()); break; case 1: path.lineTo(f(), f()); break; case 2: path.cubicTo(f(), f(), f(), f(), f(), f()); break; default: path.close(); } return path; }
    private static int mul(int c, float a) { return (Math.round((c >>> 24) * a) << 24) | (c & 0xFFFFFF); }
    /** Prepara el pincel: color, degradado o patrón. */
    private void readPaint() {
        p.reset(); p.setAntiAlias(true); patClip = null; int kind = b.get(); if (kind == 0) { p.setColor(mul(i(), alpha)); return; }
        p.setColor(mul(0xFF000000, alpha)); Shader s; if (kind == 4) { Surface src = all.get(i()); boolean rx = z(), ry = z(); mat(patM); if (src == null) { p.setColor(0); return; } BitmapShader t = new BitmapShader(src.b, rx ? Shader.TileMode.REPEAT : Shader.TileMode.CLAMP, ry ? Shader.TileMode.REPEAT : Shader.TileMode.CLAMP); p.setFilterBitmap(smooth); if (!rx || !ry) patClip = new RectF(rx ? -1e5f : 0, ry ? -1e5f : 0, rx ? 1e5f : src.b.getWidth(), ry ? 1e5f : src.b.getHeight()); t.setLocalMatrix(patM); p.setShader(t); return; }
        for (int k = 0; k < 6; k++) q[k] = f(); int n = i(); int[] c = new int[Math.max(2, n)]; float[] at = new float[c.length]; for (int k = 0; k < n; k++) { at[k] = f(); c[k] = i(); } mat(patM); if (n == 0) { p.setColor(0); return; } if (n == 1) { at[1] = 1; c[1] = c[0]; }
        if (kind == 1) s = new LinearGradient(q[0], q[1], q[2], q[3], c, at, Shader.TileMode.CLAMP);
        else if (kind == 3) { s = new SweepGradient(q[1], q[2], c, at); patM.preRotate((float) Math.toDegrees(q[0]), q[1], q[2]); }
        else if (Build.VERSION.SDK_INT >= 31 && !(q[0] == q[3] && q[1] == q[4] && q[2] < q[5])) { long[] l = new long[c.length]; for (int k = 0; k < l.length; k++) l[k] = android.graphics.Color.pack(c[k]); s = new RadialGradient(q[0], q[1], Math.max(0, q[2]), q[3], q[4], Math.max(.001f, q[5]), l, at, Shader.TileMode.CLAMP); }
        else { float R = Math.max(.001f, q[5]), k0 = q[2] / R; for (int k = 0; k < at.length; k++) at[k] = k0 + at[k] * (1 - k0); s = new RadialGradient(q[3], q[4], R, c, at, Shader.TileMode.CLAMP); }  // Android 10 y 11 no tienen el degradado de dos círculos
        s.setLocalMatrix(patM); p.setShader(s);
    }
    private void readDraw() { mat(m); alpha = f(); blend = b.get(); smooth = z(); shadow = i(); sx = f(); sy = f(); blur = f(); }
    private void readStroke() { p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(f()); p.setStrokeMiter(f()); float off = f(); int cap = b.get(), join = b.get(); p.setStrokeCap(cap == 1 ? Paint.Cap.ROUND : cap == 2 ? Paint.Cap.SQUARE : Paint.Cap.BUTT); p.setStrokeJoin(join == 1 ? Paint.Join.ROUND : join == 2 ? Paint.Join.BEVEL : Paint.Join.MITER); int n = i(); if (n > 0) { float[] d = new float[n]; for (int k = 0; k < n; k++) d[k] = f(); p.setPathEffect(new DashPathEffect(d, off)); } }
    private void readFont() { int n = i(); String[] fam = new String[n]; for (int k = 0; k < n; k++) fam[k] = s(); float size = f(); int w = i(); boolean it = z(); float sp = f(); String key = String.join(",", fam) + w + it + st.fonts.size(); Typeface t = faces.get(key); if (t == null) faces.put(key, t = st.typeface(fam, w, it)); p.setTypeface(t); p.setTextSize(size); p.setLetterSpacing(size > 0 ? sp / size : 0); p.setSubpixelText(true); }

    private interface Op { void draw(Canvas c); }
    /** Sombra, modo de mezcla y recorte del patrón. */
    private void emit(Surface t, Op o) {
        Op d = c -> { c.save(); c.concat(m); if (patClip != null) { Path k = new Path(); k.addRect(patClip, Path.Direction.CW); k.transform(patM); c.clipPath(k); } o.draw(c); c.restore(); };
        if ((shadow >>> 24) != 0 && (sx != 0 || sy != 0 || blur > 0)) { int w = t.b.getWidth(), h = t.b.getHeight(); if (tmp == null || tmp.getWidth() != w || tmp.getHeight() != h) tmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); else tmp.eraseColor(0); d.draw(new Canvas(tmp)); Bitmap a = tmp.extractAlpha(); Paint s = new Paint(Paint.ANTI_ALIAS_FLAG); s.setColor(shadow); s.setBlendMode(MODES[blend]); float sig = blur / 2; if (sig > 0) s.setMaskFilter(new BlurMaskFilter(Math.max(.01f, (sig - .5f) / .57735f), BlurMaskFilter.Blur.NORMAL)); t.c.drawBitmap(a, sx, sy, s); a.recycle(); }
        boolean whole = blend == 1 || blend == 2 || blend == 5 || blend == 7 || blend == 9; if (whole) { Paint l = new Paint(); l.setBlendMode(MODES[blend]); t.c.saveLayer(null, l); d.draw(t.c); t.c.restore(); } else { if (blend != 0) p.setBlendMode(MODES[blend]); d.draw(t.c); }
    }
    void run(byte[] data) {
        b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN); Surface t = null;
        while (b.hasRemaining()) switch (b.get()) {
            case 0: { int id = i(); all.put(id, new Surface(Bitmap.createBitmap(i(), i(), Bitmap.Config.ARGB_8888))); break; }
            case 1: all.remove(i()); break;
            case 2: t = all.get(i()); break;
            case 3: t.c.save(); break; case 4: t.c.restore(); break;
            case 5: { Path k = readPath(); k.transform(mat(m)); t.c.clipPath(k); break; }
            case 6: { readDraw(); readPaint(); Path k = readPath(); emit(t, c -> c.drawPath(k, p)); break; }
            case 7: { readDraw(); readPaint(); readStroke(); Path k = readPath(); emit(t, c -> c.drawPath(k, p)); break; }
            case 8: { readDraw(); readPaint(); readFont(); String s = s(); float x = f(), y = f(); if (z()) readStroke(); emit(t, c -> c.drawText(s, x, y, p)); break; }
            case 9: { readDraw(); Surface s = all.get(i()); float a = f(), e = f(), w = f(), h = f(); RectF d = new RectF(f(), f(), 0, 0); float dw = f(), dh = f(); d.right = d.left + dw; d.bottom = d.top + dh; if (s == null || w == 0 || h == 0) break; Bitmap sb = s == t ? s.b.copy(Bitmap.Config.ARGB_8888, false) : s.b; p.reset(); patClip = null; p.setColor(mul(0xFF000000, alpha)); p.setFilterBitmap(smooth); p.setAntiAlias(true); BitmapShader sh = new BitmapShader(sb, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP); Matrix k = new Matrix(); k.setTranslate(-a, -e); k.postScale(dw / w, dh / h); k.postTranslate(d.left, d.top); sh.setLocalMatrix(k); p.setShader(sh); emit(t, c -> c.drawRect(d, p)); break; }
            case 10: { Path k = readPath(); mat(m); p.reset(); p.setAntiAlias(true); p.setBlendMode(BlendMode.CLEAR); t.c.save(); t.c.concat(m); t.c.drawPath(k, p); t.c.restore(); break; }
            case 11: { int x = i(), y = i(), w = i(), h = i(), n = w * h * 4; ByteBuffer px = b.slice(); px.limit(n); if (!RGBA) for (int k = 0; k < n; k += 4) { byte v = px.get(k); px.put(k, px.get(k + 2)); px.put(k + 2, v); } b.position(b.position() + n); if (x == 0 && y == 0 && w == t.b.getWidth() && h == t.b.getHeight()) { t.b.copyPixelsFromBuffer(px); break; } Bitmap o = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); o.copyPixelsFromBuffer(px); p.reset(); p.setBlendMode(BlendMode.SRC); new Canvas(t.b).drawBitmap(o, x, y, p); o.recycle(); break; }
            default: throw new IllegalStateException("orden de dibujo desconocida");
        }
    }
    /** RGBA sin premultiplicar. */
    byte[] read(int id, int x, int y, int w, int h) { Surface s = all.get(id); byte[] o = new byte[w * h * 4]; int x0 = Math.max(0, x), y0 = Math.max(0, y), x1 = Math.min(s.b.getWidth(), x + w), y1 = Math.min(s.b.getHeight(), y + h); if (x1 <= x0 || y1 <= y0) return o; int W = x1 - x0; int[] px = new int[W * (y1 - y0)]; s.b.getPixels(px, 0, W, x0, y0, W, y1 - y0); for (int j = y0; j < y1; j++) for (int k = x0; k < x1; k++) { int v = px[(j - y0) * W + k - x0], n = ((j - y) * w + k - x) * 4; o[n] = (byte) (v >> 16); o[n + 1] = (byte) (v >> 8); o[n + 2] = (byte) v; o[n + 3] = (byte) (v >>> 24); } return o; }
    byte[] measure(byte[] d) { b = ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN); p.reset(); readFont(); String s = s(); Rect r = new Rect(); p.getTextBounds(s, 0, s.length(), r); Paint.FontMetrics m = p.getFontMetrics(); return new Data.Writer().f(p.measureText(s)).f(-m.ascent).f(m.descent).f(-r.left).f(r.right).f(-r.top).f(r.bottom).done(); }
    /** Decodifica una imagen y la guarda como superficie. Devuelve ancho y alto (0 si falla). */
    byte[] decode(int id, byte[] d) { BitmapFactory.Options o = new BitmapFactory.Options(); o.inMutable = true; o.inPreferredConfig = Bitmap.Config.ARGB_8888; o.inScaled = false; Bitmap x = BitmapFactory.decodeByteArray(d, 0, d.length, o); if (x == null) return new Data.Writer().i(0).i(0).done(); if (!x.isMutable() || x.getConfig() != Bitmap.Config.ARGB_8888) x = x.copy(Bitmap.Config.ARGB_8888, true); all.put(id, new Surface(x)); return new Data.Writer().i(x.getWidth()).i(x.getHeight()).done(); }
}
