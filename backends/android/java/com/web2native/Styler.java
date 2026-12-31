package com.web2native;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.text.Layout;
import android.text.Spannable;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.TextUtils;
import android.text.style.LineHeightSpan;
import android.text.style.MetricAffectingSpan;
import android.text.style.ReplacementSpan;
import com.google.android.material.color.MaterialColors;
import java.util.HashMap;

/** Colores, fuentes, texto y dibujo de cajas. Las medidas de entrada están en dp (1 px de CSS = 1 dp). */
final class Styler {
    final Context ctx; final float d; final HashMap<String, Typeface> fonts = new HashMap<>();
    Styler(Context c) { ctx = c; d = c.getResources().getDisplayMetrics().density; }
    int px(float v) { return Math.round(v * d); }

    /** Colores de Material 3 del tema actual (incluye el color dinámico de Android 12+). */
    int color(Data.Paint2 p) {
        int a; boolean dark = (ctx.getResources().getConfiguration().uiMode & 0x30) == 0x20;
        switch (p.sys) {
            case 0: return p.argb;
            case 2: case 7: a = com.google.android.material.R.attr.colorOnSurfaceVariant; break;
            case 3: case 8: a = com.google.android.material.R.attr.colorSurface; break;
            case 4: case 5: a = androidx.appcompat.R.attr.colorPrimary; break;
            case 6: a = com.google.android.material.R.attr.colorOutlineVariant; break;
            case 10: case 13: a = com.google.android.material.R.attr.colorSurfaceContainerHighest; break;
            case 12: a = com.google.android.material.R.attr.colorPrimaryContainer; break;
            case 14: a = androidx.appcompat.R.attr.colorError; break;
            default: a = com.google.android.material.R.attr.colorOnSurface;
        }
        return MaterialColors.getColor(ctx, a, dark ? 0xFFFFFFFF : 0xFF000000);
    }
    Typeface typeface(String[] fam, int weight, boolean italic) {
        Typeface base = null;
        for (String f0 : fam) {
            String f = f0.toLowerCase(java.util.Locale.ROOT); String best = null; int bd = Integer.MAX_VALUE; boolean exact = false;
            for (String k : fonts.keySet()) { String[] q = k.split("\n"); if (!q[0].equals(f)) continue; int dd = Math.abs(Integer.parseInt(q[1]) - weight) + (Boolean.parseBoolean(q[2]) != italic ? 1000 : 0); if (dd < bd) { bd = dd; best = k; exact = dd == 0; } }
            if (best != null) { if (exact) return fonts.get(best); base = fonts.get(best); break; }
            if (f.equals("system-ui") || f.equals("sans-serif") || f.equals("-apple-system") || f.equals("roboto") || f.equals("ui-sans-serif")) base = Typeface.SANS_SERIF; else if (f.equals("ui-monospace") || f.equals("monospace")) base = Typeface.MONOSPACE; else if (f.equals("serif") || f.equals("ui-serif")) base = Typeface.SERIF; else { Typeface t = Typeface.create(f0, Typeface.NORMAL); if (t != null && !t.equals(Typeface.DEFAULT)) base = t; }
            if (base != null) break;
        }
        return Typeface.create(base == null ? Typeface.DEFAULT : base, Math.max(1, Math.min(1000, weight)), italic);
    }

    // ================================================================ texto
    /** Aplica fuente, color y decoración de un rango. */
    /** Skia calcula sigma = 0.57735 * radio + 0.5. */
    static float radius(float sigma) { return sigma <= .5f ? 0 : (sigma - .5f) / .57735f; }
    static final class RunSpan extends MetricAffectingSpan {
        final int index, color, bg, deco; final Typeface tf; final float size, spacing, rise; Data.Shadow sh; float d; Styler st;
        RunSpan(Styler s, Data.Run r, int i) { index = i; color = s.color(r.color); bg = r.background.empty() ? 0 : s.color(r.background); deco = r.deco; tf = s.typeface(r.family, r.weight, r.italic); size = r.size * s.d; spacing = r.size > 0 ? r.spacing / r.size : 0; rise = r.rise * s.d; if (r.shadow.length == 1) { sh = r.shadow[0]; d = s.d; st = s; } }
        @Override public void updateMeasureState(TextPaint p) { p.setTypeface(tf); p.setTextSize(size); p.setLetterSpacing(spacing); p.baselineShift -= Math.round(rise); }
        @Override public void updateDrawState(TextPaint p) { updateMeasureState(p); p.setColor(color); p.bgColor = bg; p.setUnderlineText((deco & 1) != 0); p.setStrikeThruText((deco & 2) != 0); if (sh != null) p.setShadowLayer(Math.max(.01f, radius(sh.blur * d / 2)), sh.x * d, sh.y * d, st.color(sh.color)); }
    }
    /** line-height de CSS: reparte el espacio extra arriba y abajo de la línea. */
    static final class LineSpan implements LineHeightSpan {
        final int h; LineSpan(int h) { this.h = h; }
        @Override public void chooseHeight(CharSequence t, int s, int e, int v, int lh, Paint.FontMetricsInt f) { int cur = f.descent - f.ascent, ex = h - cur; f.ascent -= Math.floorDiv(ex + 1, 2); f.descent = f.ascent + h; f.top = f.ascent; f.bottom = f.descent; }
    }
    /** Párrafo de un editor: alto de línea propio y separación antes de la primera línea. */
    static final class ParaSpan implements LineHeightSpan { final int at, before, line; ParaSpan(int at, int before, int line) { this.at = at; this.before = before; this.line = line; } @Override public void chooseHeight(CharSequence t, int s, int e, int v, int lh, Paint.FontMetricsInt f) { if (line > 0) new LineSpan(line).chooseHeight(t, s, e, v, lh, f); if (s == at) { f.ascent -= before; f.top = f.ascent; } } }
    /** Espacio para un control dentro del texto. */
    static final class GapSpan extends ReplacementSpan {
        final int w, up, down; GapSpan(int w, int up, int down) { this.w = w; this.up = up; this.down = down; }
        @Override public int getSize(Paint p, CharSequence t, int s, int e, Paint.FontMetricsInt f) { if (f != null) { f.ascent = f.top = -up; f.descent = f.bottom = down; } return w; }
        @Override public void draw(Canvas c, CharSequence t, int s, int e, float x, int top, int y, int bottom, Paint p) {}
    }
    Spannable spans(Data.Text t) {
        SpannableStringBuilder b = new SpannableStringBuilder();
        for (int i = 0; i < t.runs.length; i++) { Data.Run r = t.runs[i]; int a = b.length(); b.append(r.text); if (b.length() == a) continue; b.setSpan(new RunSpan(this, r, i), a, b.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); if (r.attachment >= 0) { float[] q = t.att[r.attachment]; b.setSpan(new GapSpan(Math.round(q[0] * d), Math.round(q[2] * d), Math.round((q[1] - q[2]) * d)), a, b.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); } }
        if (t.editable) { int a = 0; for (float[] q : t.paras) { int e = a; while (e < b.length() && b.charAt(e) != '\n') e++; if (e < b.length()) e++; if (e > a) { b.setSpan(new ParaSpan(a, Math.round(q[0] * d), Math.round(q[3] * d)), a, e, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); if (q[1] != 0 || q[2] != 0) b.setSpan(new android.text.style.LeadingMarginSpan.Standard(Math.round(q[2] * d), Math.round(q[1] * d)), a, e, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); if ((int) q[4] != t.align) b.setSpan(new android.text.style.AlignmentSpan.Standard(align((int) q[4])), a, e, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); } a = e; } return b; }
        if (t.lineHeight > 0 && b.length() > 0) b.setSpan(new LineSpan(Math.round(t.lineHeight * d)), 0, b.length(), Spanned.SPAN_INCLUSIVE_INCLUSIVE); if (t.indent != 0 && b.length() > 0) b.setSpan(new android.text.style.LeadingMarginSpan.Standard(Math.round(t.indent * d), 0), 0, b.length(), Spanned.SPAN_INCLUSIVE_INCLUSIVE); return b;
    }
    /** Texto pintado como su sombra i: cada tramo con el color y el desenfoque de esa sombra. */
    CharSequence shadowLayer(Data.Text t, int i) { SpannableStringBuilder b = new SpannableStringBuilder(spans(t)); int a = 0; for (Data.Run r : t.runs) { int e = a + r.text.length(); Data.Shadow h = i < r.shadow.length ? r.shadow[i] : null; if (e > a) b.setSpan(new android.text.style.CharacterStyle() { @Override public void updateDrawState(TextPaint p) { p.setColor(h == null ? 0 : color(h.color)); p.bgColor = 0; p.clearShadowLayer(); float q = h == null ? 0 : radius(h.blur * d / 2); p.setMaskFilter(q > 0 ? new android.graphics.BlurMaskFilter(q, android.graphics.BlurMaskFilter.Blur.NORMAL) : null); } }, a, e, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE); a = e; } return b; }
    TextPaint paint() { TextPaint p = new TextPaint(Paint.ANTI_ALIAS_FLAG); p.density = d; return p; }
    static Layout.Alignment align(int a) { return a == 3 ? Layout.Alignment.ALIGN_CENTER : a == 2 || a == 5 ? Layout.Alignment.ALIGN_OPPOSITE : Layout.Alignment.ALIGN_NORMAL; }
    /** Con line-height: normal, la línea crece con las fuentes de respaldo (símbolos, emoji); con un valor fijo solo cuenta la fuente principal, como en CSS. Al medir y al dibujar debe ser igual. */
    static boolean fallbacks(Data.Text t) { return t.lineHeight <= 0; }
    /** Espacio que el dibujo puede ocupar arriba y abajo de la línea: line-height pequeño, símbolos altos o tonos apilados. TextView recorta lo que sale de su relleno. */
    int overflow(Data.Text t) {
        float m = 0;
        for (Data.Run r : t.runs) { float k = 1.2f; for (int i = 0; i < r.text.length() && k < 2; i++) { char c = r.text.charAt(i); if (c >= 0x2000 && c != '\uFFFC' || c >= 0x590 && c < 0x1E00) k = 2; } m = Math.max(m, r.size * k - (t.lineHeight > 0 ? t.lineHeight : r.size * 1.2f)); }
        return (int) Math.ceil(m / 2 * d);
    }
    StaticLayout layout(CharSequence s, Data.Text t, int width) {
        StaticLayout.Builder b = StaticLayout.Builder.obtain(s, 0, s.length(), paint(), Math.max(0, width)).setAlignment(align(t.align)).setIncludePad(false).setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE).setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE).setUseLineSpacingFromFallbacks(fallbacks(t)); if (t.ellipsis && !t.wrap) b.setMaxLines(1).setEllipsize(TextUtils.TruncateAt.END).setEllipsizedWidth(width); return b.build();
    }
    float natural(CharSequence s) { float w = 0; int a = 0; for (int i = 0; i <= s.length(); i++) if (i == s.length() || s.charAt(i) == '\n') { w = Math.max(w, Layout.getDesiredWidth(s, a, i, paint())); a = i + 1; } return (float) Math.ceil(w); }
    byte[] measure(float maxW, Data.Text t) {
        CharSequence s = spans(t); Data.Writer o = new Data.Writer(); float w;
        if (maxW == 0 && t.wrap) { w = 0; int a = 0; for (int i = 0; i <= s.length(); i++) { char c = i < s.length() ? s.charAt(i) : ' '; boolean cjk = c >= 0x2E80 && c <= 0x9FFF; if (c != ' ' && c != '\n' && c != '\uFFFC' && !cjk && i < s.length()) continue; if (i > a) w = Math.max(w, Layout.getDesiredWidth(s, a, i, paint())); if (cjk) w = Math.max(w, Layout.getDesiredWidth(s, i, i + 1, paint())); a = i + 1; } for (float[] q : t.att) w = Math.max(w, q[0] * d); o.f((float) Math.ceil(w) / d).f(0).f(0).f(0); for (float[] ignored : t.att) o.f(0).f(0).f(0).f(0); return o.done(); }
        boolean inf = maxW < 0 || (!t.wrap && !t.ellipsis); int width = inf ? (int) natural(s) + px(Math.max(0, t.indent)) : Math.round(maxW * d); StaticLayout l = layout(s, t, width); w = 0; for (int i = 0; i < l.getLineCount(); i++) w = Math.max(w, l.getLineWidth(i)); int n = l.getLineCount();
        o.f((inf ? width : (float) Math.ceil(w)) / d).f(l.getHeight() / d).f(n > 0 ? l.getLineBaseline(0) / d : 0).f(n > 0 ? l.getLineBaseline(n - 1) / d : 0);
        float[][] pos = new float[t.att.length][]; int c = 0; for (Data.Run r : t.runs) { if (r.attachment >= 0) { int ln = l.getLineForOffset(c); float[] q = t.att[r.attachment]; pos[r.attachment] = new float[]{l.getPrimaryHorizontal(c) / d, l.getLineBaseline(ln) / d - q[2], q[0], q[1]}; } c += r.text.length(); } for (float[] q : pos) for (int k = 0; k < 4; k++) o.f(q == null ? 0 : q[k]); return o.done();
    }

    // ================================================================ cajas
    Path rounded(RectF r, float[] q, float dx) { Path p = new Path(); float[] v = new float[8]; for (int i = 0; i < 4; i++) v[i * 2] = v[i * 2 + 1] = q[i] <= 0 ? 0 : Math.max(0, q[i] * d + dx); p.addRoundRect(r, v, Path.Direction.CW); return p; }
    void draw(Canvas c, Data.Style s, RectF r) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); Path outer = rounded(r, s.radius, 0);
        for (int i = s.shadow.length; i-- > 0;) { Data.Shadow h = s.shadow[i]; if (h.inset) continue; float sp = h.spread * d; RectF q = new RectF(r); q.inset(-sp, -sp); int col = color(h.color); c.save(); c.clipOutPath(outer); p.reset(); p.setAntiAlias(true); if (h.blur <= 0) { q.offset(h.x * d, h.y * d); p.setColor(col); } else { p.setColor(col | 0xFF000000); p.setShadowLayer(Math.max(.01f, (h.blur * d / 2 - .5f) / .57735f), h.x * d, h.y * d, col); } c.drawPath(rounded(q, s.radius, sp), p); c.restore(); }  // solo la parte exterior a la caja
        p.reset(); p.setAntiAlias(true); if (!s.background.empty()) { p.setColor(color(s.background)); c.drawPath(outer, p); }
        for (int i = s.gradient.length; i-- > 0;) { Data.Gradient g = s.gradient[i]; int[] cs = new int[g.colors.length]; for (int k = 0; k < cs.length; k++) cs[k] = color(g.colors[k]); double a = Math.toRadians(g.angle), sx = Math.sin(a), sy = -Math.cos(a), len = Math.abs(r.width() * sx) + Math.abs(r.height() * sy); float cx = r.centerX(), cy = r.centerY(); p.setShader(g.radial ? new RadialGradient(cx, cy, Math.max(.01f, (float) Math.hypot(r.width() / 2, r.height() / 2)), cs, g.pos, Shader.TileMode.CLAMP) : new LinearGradient((float) (cx - sx * len / 2), (float) (cy - sy * len / 2), (float) (cx + sx * len / 2), (float) (cy + sy * len / 2), cs, g.pos, Shader.TileMode.CLAMP)); p.setColor(0xFF000000); c.drawPath(outer, p); p.setShader(null); }
        for (int i = s.shadow.length; i-- > 0;) { Data.Shadow h = s.shadow[i]; if (!h.inset) continue; float[] w = s.border; RectF q = new RectF(r.left + w[3] * d, r.top + w[0] * d, r.right - w[1] * d, r.bottom - w[2] * d); float[] ri = {s.radius[0] - Math.max(w[0], w[3]), s.radius[1] - Math.max(w[0], w[1]), s.radius[2] - Math.max(w[2], w[1]), s.radius[3] - Math.max(w[2], w[3])}; c.save(); c.clipPath(rounded(q, ri, 0)); RectF hole = new RectF(q); hole.inset(h.spread * d, h.spread * d); Path ring = hole.width() > 0 && hole.height() > 0 ? rounded(hole, ri, -h.spread * d) : new Path(); float far = (h.blur + Math.abs(h.x) + Math.abs(h.y) + 8) * d; RectF big = new RectF(q); big.inset(-far, -far); ring.addRect(big, Path.Direction.CW); ring.setFillType(Path.FillType.EVEN_ODD); ring.offset(h.x * d, h.y * d); p.reset(); p.setAntiAlias(true); p.setColor(color(h.color)); if (h.blur > 0) p.setMaskFilter(new android.graphics.BlurMaskFilter(Math.max(.01f, (h.blur * d / 2 - .5f) / .57735f), android.graphics.BlurMaskFilter.Blur.NORMAL)); c.drawPath(ring, p); p.reset(); p.setAntiAlias(true); c.restore(); }
        float[] b = s.border; if (b[0] + b[1] + b[2] + b[3] <= 0) return; RectF in = new RectF(r.left + b[3] * d, r.top + b[0] * d, r.right - b[1] * d, r.bottom - b[2] * d); float[] ri = {s.radius[0] - Math.max(b[0], b[3]), s.radius[1] - Math.max(b[0], b[1]), s.radius[2] - Math.max(b[2], b[1]), s.radius[3] - Math.max(b[2], b[3])}; boolean same = true; for (int i = 1; i < 4; i++) same &= b[i] == b[0] && s.borderColor[i].same(s.borderColor[0]) && s.borderStyle[i] == s.borderStyle[0];
        Path ring = new Path(outer); ring.op(rounded(in, ri, 0), Path.Op.DIFFERENCE); if (same && s.borderStyle[0] == 1) { p.setColor(color(s.borderColor[0])); c.drawPath(ring, p); return; }
        float[][] t = {{r.left, r.top, r.right, r.top, in.right, in.top, in.left, in.top}, {r.right, r.top, r.right, r.bottom, in.right, in.bottom, in.right, in.top}, {r.right, r.bottom, r.left, r.bottom, in.left, in.bottom, in.right, in.bottom}, {r.left, r.bottom, r.left, r.top, in.left, in.top, in.left, in.bottom}};
        for (int i = 0; i < 4; i++) { if (b[i] <= 0 || s.borderColor[i].empty()) continue; Path q = new Path(); q.moveTo(t[i][0], t[i][1]); for (int k = 2; k < 8; k += 2) q.lineTo(t[i][k], t[i][k + 1]); q.close(); c.save(); c.clipPath(q); p.setColor(color(s.borderColor[i])); float w = b[i] * d; if (s.borderStyle[i] == 2 || s.borderStyle[i] == 3) { RectF m = new RectF(r); m.inset(w / 2, w / 2); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(w); boolean dot = s.borderStyle[i] == 3; p.setStrokeCap(dot ? Paint.Cap.ROUND : Paint.Cap.BUTT); p.setPathEffect(new DashPathEffect(dot ? new float[]{.01f, w * 2} : new float[]{w * 3, w * 3}, 0)); c.drawPath(rounded(m, s.radius, -w / 2), p); p.setStyle(Paint.Style.FILL); p.setPathEffect(null); } else c.drawPath(ring, p); c.restore(); }
    }
}
