package com.web2native;

import android.graphics.Bitmap;
import android.graphics.BlendMode;
import android.graphics.Canvas;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.RenderEffect;
import android.graphics.Shader;
import android.os.Build;
import android.view.View;
import android.view.ViewGroup;

/** filter, backdrop-filter y mix-blend-mode. Android 12 usa RenderEffect. En versiones anteriores, y para el fondo, el desenfoque es el del núcleo (C++). */
final class Effects {
    static boolean soft = Build.VERSION.SDK_INT < 31;
    static native void apply(int[] px, int w, int h, float[] stages, float k);
    static float[] pack(Styler st, Data.Stage[] l) {  // 0 + matriz, 1 + sigma, 2 + x, y, blur, color
        int n = 0; for (Data.Stage s : l) n += s.m != null ? 21 : s.drop != null ? 8 : 2; float[] o = new float[n]; int i = 0; for (Data.Stage s : l) if (s.m != null) { o[i++] = 0; for (float v : s.m) o[i++] = v; } else if (s.drop != null) { int c = st.color(s.drop.color); o[i++] = 2; o[i++] = s.drop.x; o[i++] = s.drop.y; o[i++] = s.drop.blur; o[i++] = c >>> 24; o[i++] = c >> 16 & 255; o[i++] = c >> 8 & 255; o[i++] = c & 255; } else { o[i++] = 1; o[i++] = s.blur; } return o;
    }
    static ColorMatrixColorFilter matrix(float[] m) { float[] q = m.clone(); for (int i = 4; i < 20; i += 5) q[i] *= 255; return new ColorMatrixColorFilter(q); }
    static float pad(Data.Stage[] l) { float p = 0; for (Data.Stage s : l) if (s.drop != null) p += s.drop.blur * 3 + Math.max(Math.abs(s.drop.x), Math.abs(s.drop.y)); else if (s.m == null) p += s.blur * 3; return (float) Math.ceil(p); }
    static BlendMode blend(int b) { switch (b) { case 1: return BlendMode.MULTIPLY; case 2: return BlendMode.SCREEN; case 3: return BlendMode.OVERLAY; case 4: return BlendMode.DARKEN; case 5: return BlendMode.LIGHTEN; case 6: return BlendMode.COLOR_DODGE; case 7: return BlendMode.COLOR_BURN; case 8: return BlendMode.HARD_LIGHT; case 9: return BlendMode.SOFT_LIGHT; case 10: return BlendMode.DIFFERENCE; case 11: return BlendMode.EXCLUSION; case 12: return BlendMode.HUE; case 13: return BlendMode.SATURATION; case 14: return BlendMode.COLOR; case 15: return BlendMode.LUMINOSITY; case 16: return BlendMode.PLUS; default: return BlendMode.SRC_OVER; } }

    static void set(W2NBox v) {
        Data.Style s = v.style; Paint p = null; if (s.blend != 0) { p = new Paint(); p.setBlendMode(blend(s.blend)); } boolean color = s.filter.length == 1 && s.filter[0].m != null; if (color) { if (p == null) p = new Paint(); p.setColorFilter(matrix(s.filter[0].m)); }
        if (!soft && Build.VERSION.SDK_INT >= 31) v.setRenderEffect(color || s.filter.length == 0 ? null : chain(v.st, s.filter));
        boolean layer = p != null || s.isolate; if (layer || v.getLayerType() != View.LAYER_TYPE_NONE) v.setLayerType(layer ? View.LAYER_TYPE_HARDWARE : View.LAYER_TYPE_NONE, p);
    }
    @androidx.annotation.RequiresApi(31) private static RenderEffect chain(Styler st, Data.Stage[] l) {
        RenderEffect e = null; for (Data.Stage s : l) {
            if (s.m != null) e = e == null ? RenderEffect.createColorFilterEffect(matrix(s.m)) : RenderEffect.createColorFilterEffect(matrix(s.m), e);
            else if (s.drop != null) { if (e == null) e = RenderEffect.createOffsetEffect(0, 0); int c = st.color(s.drop.color); float[] m = {0, 0, 0, 0, (c >> 16 & 255) / 255f, 0, 0, 0, 0, (c >> 8 & 255) / 255f, 0, 0, 0, 0, (c & 255) / 255f, 0, 0, 0, (c >>> 24) / 255f, 0}; RenderEffect k = RenderEffect.createOffsetEffect(s.drop.x * st.d, s.drop.y * st.d, RenderEffect.createColorFilterEffect(matrix(m), e)); float r = Styler.radius(s.drop.blur * st.d); if (r > 0) k = RenderEffect.createBlurEffect(r, r, k, Shader.TileMode.DECAL); e = RenderEffect.createBlendModeEffect(k, e, BlendMode.SRC_OVER); }
            else { float r = Styler.radius(s.blur * st.d); if (r <= 0) continue; e = e == null ? RenderEffect.createBlurEffect(r, r, Shader.TileMode.DECAL) : RenderEffect.createBlurEffect(r, r, e, Shader.TileMode.DECAL); } } return e;
    }
    static boolean byHand(W2NBox v, Canvas c) { Data.Stage[] f = v.style.filter; return (soft || !c.isHardwareAccelerated()) && f.length > 0 && !(f.length == 1 && f[0].m != null); }
    interface Draw { void on(Canvas c); }
    /** Dibuja la vista en un Bitmap, le aplica los filtros y la muestra. */
    static void draw(W2NBox v, Canvas c, Draw self) {
        float k = Math.min(1, 1024f / Math.max(1, Math.max(v.getWidth(), v.getHeight()))), d = v.st.d; int p = Math.round(pad(v.style.filter) * d), W = Math.round((v.getWidth() + 2 * p) * k), H = Math.round((v.getHeight() + 2 * p) * k); if (W < 1 || H < 1) return;
        Bitmap b = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888); Canvas q = new Canvas(b); q.scale(k, k); q.translate(p, p); self.on(q); run(v.st, b, v.style.filter, d * k); Paint f = new Paint(Paint.FILTER_BITMAP_FLAG); c.drawBitmap(b, null, new RectF(-p, -p, v.getWidth() + p, v.getHeight() + p), f);
    }
    static void run(Styler st, Bitmap b, Data.Stage[] l, float k) { int w = b.getWidth(), h = b.getHeight(); int[] px = new int[w * h]; b.getPixels(px, 0, w, 0, 0, w, h); apply(px, w, h, pack(st, l), k); b.setPixels(px, 0, w, 0, 0, w, h); }

    // backdrop-filter: se dibuja lo que hay detrás de la vista, a menor resolución, antes de cada cuadro.
    static W2NBox stop; static boolean reached;
    static Bitmap behind(W2NHost host, W2NBox v) {
        int W = v.getWidth(), H = v.getHeight(); if (W < 1 || H < 1 || !v.isShown()) return null; float d = v.st.d, sig = 0; for (Data.Stage s : v.style.backdrop) sig = Math.max(sig, s.blur); int p = Math.round(Math.min(sig * 3 * d, 96)); float k = Math.min(1 / (sig * d > 6 ? 4f : sig * d > 2 ? 2f : 1f), 1024f / Math.max(W, H));
        Bitmap b = Bitmap.createBitmap(Math.max(1, Math.round((W + 2 * p) * k)), Math.max(1, Math.round((H + 2 * p) * k)), Bitmap.Config.ARGB_8888); Canvas c = new Canvas(b); c.scale(k, k); c.translate(p, p); android.graphics.Matrix m = new android.graphics.Matrix(), i = new android.graphics.Matrix(); View x = v; while (x != host && x != null) { android.graphics.Matrix t = new android.graphics.Matrix(x.getMatrix()); t.postTranslate(x.getLeft(), x.getTop()); m.postConcat(t); x = x.getParent() instanceof View ? (View) x.getParent() : null; if (x != null) m.postTranslate(-x.getScrollX(), -x.getScrollY()); } if (m.invert(i)) c.concat(i);
        W2NBox was = stop; boolean r0 = reached; stop = v; reached = false; try { host.draw(c); } finally { stop = was; reached = r0; } run(v.st, b, v.style.backdrop, d * k); v.backPad = p; return b;
    }
    private Effects() {}
}
