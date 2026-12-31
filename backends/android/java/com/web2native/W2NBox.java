package com.web2native;

import android.annotation.SuppressLint;
import android.content.Context;
import android.content.res.Configuration;
import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.RectF;
import android.text.Editable;
import android.text.InputType;
import android.text.Layout;
import android.text.Spannable;
import android.text.Spanned;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.widget.ArrayAdapter;
import android.widget.CompoundButton;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.TableLayout;
import android.widget.TableRow;
import android.widget.TextView;
import androidx.appcompat.widget.AppCompatButton;
import androidx.appcompat.widget.AppCompatEditText;
import androidx.appcompat.widget.AppCompatTextView;
import androidx.core.view.ViewCompat;
import androidx.core.widget.NestedScrollView;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.checkbox.MaterialCheckBox;
import com.google.android.material.materialswitch.MaterialSwitch;
import com.google.android.material.progressindicator.LinearProgressIndicator;
import com.google.android.material.radiobutton.MaterialRadioButton;
import com.google.android.material.slider.Slider;
import com.google.android.material.textfield.MaterialAutoCompleteTextView;
import com.google.android.material.textfield.TextInputEditText;
import com.google.android.material.textfield.TextInputLayout;

/** Una caja del layout. Contiene su decoración, sus hijos y, si corresponde, un widget de Material. */
@SuppressLint("ViewConstructor")
final class W2NBox extends ViewGroup {
    static final int CONTAINER = 0, SCROLL = 1, TEXT = 2, IMAGE = 3, BUTTON = 4, FIELD = 5, AREA = 6, CHECK = 7, RADIO = 8, SWITCH = 9, SELECT = 10, SLIDER = 11, PROGRESS = 12, TABLE = 13, CANVAS = 14, VIDEO = 15, EDITOR = 16;
    final W2NHost host; final Styler st; final int vid, kind; Data.Style style = new Data.Style(); Data.Control ctl; Data.Table table; Data.Text text; float x, y, w, h; final float[] inset = new float[4];
    View inner; Content content; boolean quiet; float cw, ch;

    /** Contenido de un scroll: coloca a los hijos en su posición absoluta. */
    static final class Content extends ViewGroup {
        final W2NBox box; Content(W2NBox b) { super(b.getContext()); box = b; setClipChildren(false); }
        @Override public boolean dispatchTouchEvent(MotionEvent e) { Boolean r = box.host.jump(this, e); return r != null ? r : super.dispatchTouchEvent(e); }
        @Override protected void onMeasure(int a, int b) { setMeasuredDimension(box.st.px(box.cw), box.st.px(box.ch)); for (int i = 0; i < getChildCount(); i++) ((W2NBox) getChildAt(i)).measureSelf(); }
        @Override protected void onLayout(boolean c, int l, int t, int r, int b) { for (int i = 0; i < getChildCount(); i++) ((W2NBox) getChildAt(i)).place(-box.style.border[3], -box.style.border[0]); }
    }
    @Override public boolean dispatchTouchEvent(MotionEvent e) { Boolean r = host.jump(this, e); return r != null ? r : super.dispatchTouchEvent(e); }
    W2NBox(W2NHost h, int id, int kind) {
        super(h.getContext()); host = h; st = h.st; vid = id; this.kind = kind; setWillNotDraw(false); setClipChildren(false); setClipToPadding(false); Context c = getContext();
        if (kind == SCROLL) { NestedScrollView v = new NestedScrollView(c); HorizontalScrollView q = new HorizontalScrollView(c) { @Override public boolean onInterceptTouchEvent(MotionEvent e) { return style.scrollX && super.onInterceptTouchEvent(e); } @Override public boolean onTouchEvent(MotionEvent e) { return style.scrollX && super.onTouchEvent(e); } }; content = new Content(this); q.addView(content); q.setHorizontalScrollBarEnabled(false); v.addView(q, new LayoutParams(-1, -2)); View.OnScrollChangeListener l = (a, x1, y1, x0, y0) -> scrolled(); v.setOnScrollChangeListener((NestedScrollView.OnScrollChangeListener) (a, x1, y1, x0, y0) -> l.onScrollChange(a, x1, y1, x0, y0)); q.setOnScrollChangeListener(l); inner = v; addView(v); }
        else if (kind == TEXT) { AppCompatTextView t = new AppCompatTextView(c) { @Override protected void onSelectionChanged(int a, int b) { super.onSelectionChanged(a, b); if (text != null && text.selectable) selected(this, a, b); } }; t.setIncludeFontPadding(false); t.setPadding(0, 0, 0, 0); t.setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE); t.setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE); inner = t; addView(t); }
        else if (kind == IMAGE) { inner = new ImageView(c); addView(inner); }
        else if (kind == EDITOR) { inner = new Editor(this); addView(inner); }
    }
    ViewGroup kids() { return kind == SCROLL ? content : this; }

    // ================================================================ medida y posición: el núcleo decide el tamaño
    /** Tamaño CSS de la caja en píxeles: el que se dibuja, gira y recibe toques. */
    int rw() { return Math.max(0, st.px(x + w) - st.px(x)); } int rh() { return Math.max(0, st.px(y + h) - st.px(y)); }
    /** Tamaño de la vista. Android trata como invisible (TalkBack incluido) lo que sale de una vista de tamaño 0: esa caja mide lo que ocupan sus hijos. */
    int pw() { return grown(rw(), true); } int ph() { return grown(rh(), false); }
    private int grown(int v, boolean wide) {
        if (v > 0 || getChildCount() == 0) return v;
        int m = 1; if (kind != SCROLL && !style.clip) for (int i = 0; i < getChildCount(); i++) if (getChildAt(i) instanceof W2NBox) { W2NBox c = (W2NBox) getChildAt(i); m = Math.max(m, wide ? st.px(c.x) + c.pw() : st.px(c.y) + c.ph()); }
        return m;
    }
    private static int ex(int v) { return MeasureSpec.makeMeasureSpec(Math.max(0, v), MeasureSpec.EXACTLY); }
    int[] innerRect() {  // izquierda, arriba, ancho, alto
        int W = pw(), H = ph(); float[] b = style.border; if (kind == SCROLL) return new int[]{st.px(b[3]), st.px(b[0]), W - st.px(b[3]) - st.px(b[1]), H - st.px(b[0]) - st.px(b[2])};
        if (kind == TEXT || kind == EDITOR) { boolean free = text != null && !text.wrap && !text.ellipsis && (text.align == 0 || text.align == 1); int o = inner.getPaddingTop(); return new int[]{0, -o, free ? Math.max(st.px(w), (int) st.natural(((TextView) inner).getText()) + st.px(Math.max(0, text.indent)) + 1) : st.px(w), H + 2 * o}; }
        if (kind == IMAGE || kind == CANVAS || kind == VIDEO || (ctl != null && !ctl.natural && kind != BUTTON)) return new int[]{st.px(inset[3]), st.px(inset[0]), W - st.px(inset[1]) - st.px(inset[3]), H - st.px(inset[0]) - st.px(inset[2])}; return new int[]{0, 0, W, H};
    }
    void measureSelf() { measure(ex(pw()), ex(ph())); }
    @Override protected void onMeasure(int a, int b) { setMeasuredDimension(pw(), ph()); if (inner != null) { int[] r = innerRect(); inner.measure(ex(r[2]), ex(r[3])); } for (int i = 0; i < getChildCount(); i++) if (getChildAt(i) instanceof W2NBox) ((W2NBox) getChildAt(i)).measureSelf(); }
    @Override protected void onLayout(boolean c, int l, int t, int r, int b) { if (inner != null) { int[] q = innerRect(); inner.layout(q[0], q[1], q[0] + q[2], q[1] + q[3]); } for (int i = 0; i < getChildCount(); i++) if (getChildAt(i) instanceof W2NBox) ((W2NBox) getChildAt(i)).place(0, 0); }
    void place(float dx, float dy) { int l = st.px(x) + st.px(dx), t = st.px(y) + st.px(dy); layout(l, t, l + pw(), t + ph()); }
    private boolean moving, moved; int toX, toY;  // último destino pedido por la página
    private void scrolled() { if (moving) { moved = true; return; } host.action(vid, W2NHost.A_SCROLL, ((ViewGroup) inner).getChildAt(0).getScrollX() / st.d + "," + inner.getScrollY() / st.d, 0); }
    /** Los dos ejes son vistas distintas: se avisa una sola vez, con los dos ya puestos. */
    void scrollNow(int px, int py) { moving = true; moved = false; inner.scrollTo(0, py); ((ViewGroup) inner).getChildAt(0).scrollTo(px, 0); moving = false; if (moved) scrolled(); }
    /** Una caja que solo cambia de lugar se mueve sin pedir otro pase de layout, que recorre todos sus antecesores. */
    private boolean moveOnly(int ow, int oh, int tw, int th, float[] oi) {
        android.view.ViewParent p = getParent(); if (!isLaidOut() || isLayoutRequested() || p == null || p.isLayoutRequested() || rw() != ow || rh() != oh || st.px(w) != tw || st.px(h) != th || !java.util.Arrays.equals(oi, inset)) return false; float dx = 0, dy = 0;
        if (p instanceof Content) { W2NBox b = ((Content) p).box; dx = -b.style.border[3]; dy = -b.style.border[0]; } else if (p instanceof W2NBox) { W2NBox b = (W2NBox) p; if (b.rw() == 0 || b.rh() == 0) return false; } else if (p != host) return false;  // una caja de tamaño 0 mide lo que ocupan sus hijos
        offsetLeftAndRight(st.px(x) + st.px(dx) - getLeft()); offsetTopAndBottom(st.px(y) + st.px(dy) - getTop()); return true;
    }
    void setFrame(Data.Reader r) { int ow = rw(), oh = rh(), tw = st.px(w), th = st.px(h); float[] oi = inset.clone(); x = r.f(); y = r.f(); w = r.f(); h = r.f(); for (int i = 0; i < 4; i++) inset[i] = r.f(); if (moveOnly(ow, oh, tw, th, oi)) return; fitSlider(); applyTransform(); requestLayout(); if (getParent() != null) ((View) getParent()).requestLayout(); invalidate(); }
    void setStyle(Data.Style s) {
        boolean same = style.clip == s.clip && java.util.Arrays.equals(style.border, s.border); style = s; setAlpha(s.opacity); setVisibility(s.visible ? VISIBLE : INVISIBLE); applyTransform(); if (kind == IMAGE) { ImageView.ScaleType[] f = {ImageView.ScaleType.FIT_XY, ImageView.ScaleType.FIT_CENTER, ImageView.ScaleType.CENTER_CROP, ImageView.ScaleType.CENTER, ImageView.ScaleType.CENTER_INSIDE}; ((ImageView) inner).setScaleType(f[s.fit]); } if (kind == VIDEO && inner != null && ((Media.Screen) inner).fit != s.fit) { ((Media.Screen) inner).fit = s.fit; ((Media.Screen) inner).place(); }
        View a = inner != null && kind != SCROLL ? inner : this; if (!s.label.isEmpty()) { a.setContentDescription(s.label); } if (s.role.equals("heading")) ViewCompat.setAccessibilityHeading(this, true); Effects.set(this); host.backdrop(this, s.backdrop.length > 0); if (!same) requestLayout(); invalidate();
    }
    Bitmap back; int backPad;
    /** El núcleo entrega una matriz respecto al centro. Las de traslación, escala y rotación usan las propiedades de View. */
    private Matrix free;
    private void applyTransform() { float[] m = style.m; setPivotX(rw() / 2f); setPivotY(rh() / 2f); setTranslationX(m[4] * st.d); setTranslationY(m[5] * st.d); double sx = Math.hypot(m[0], m[1]), rot = Math.atan2(m[1], m[0]), sy = Math.hypot(m[2], m[3]); boolean rigid = Math.abs(m[0] * m[2] + m[1] * m[3]) < 1e-4; if (m[0] * m[3] - m[1] * m[2] < 0) sy = -sy; free = null; if (rigid) { setScaleX((float) sx); setScaleY((float) sy); setRotation((float) Math.toDegrees(rot)); } else { setScaleX(1); setScaleY(1); setRotation(0); free = new Matrix(); free.setValues(new float[]{m[0], m[2], 0, m[1], m[3], 0, 0, 0, 1}); free.preTranslate(-pw() / 2f, -ph() / 2f); free.postTranslate(pw() / 2f, ph() / 2f); } }

    // ================================================================ dibujo
    @Override public void draw(Canvas c) { if (Effects.reached) return; if (Effects.stop == this) { Effects.reached = true; return; } if (Effects.byHand(this, c)) Effects.draw(this, c, this::draw0); else draw0(c); }
    private void draw0(Canvas c) { if (free == null && style.poly.length < 6) { super.draw(c); return; } c.save(); if (free != null) c.concat(free); if (style.poly.length >= 6) { float[] q = style.poly; android.graphics.Path k = new android.graphics.Path(); k.moveTo(q[0] * st.d, q[1] * st.d); for (int i = 2; i + 1 < q.length; i += 2) k.lineTo(q[i] * st.d, q[i + 1] * st.d); k.close(); c.clipPath(k); } super.draw(c); c.restore(); }
    @Override protected void onDraw(Canvas c) { if (back != null && style.backdrop.length > 0) { c.save(); float[] rr = style.radius; c.clipPath(st.rounded(new RectF(0, 0, getWidth(), getHeight()), rr, 0)); pic.setFilterBitmap(true); c.drawBitmap(back, null, new RectF(-backPad, -backPad, getWidth() + backPad, getHeight() + backPad), pic); c.restore(); } st.draw(c, style, new RectF(0, 0, rw(), rh())); if (bmp != null) { int[] r = innerRect(); pic.setFilterBitmap(!style.pixelated); c.drawBitmap(bmp, null, new RectF(r[0], r[1], r[0] + r[2], r[1] + r[3]), pic); } shadows(c); }

    // ================================================================ canvas: un Bitmap (2D, SVG, fondos) o un TextureView (WebGL)
    android.graphics.Bitmap bmp; private final android.graphics.Paint pic = new android.graphics.Paint(); private android.view.TextureView tv; private int gw, gh;
    Styler st() { return st; }
    void setMedia(Media.Screen s) { if (inner == s) return; if (inner != null) removeView(inner); inner = s; if (s != null) { if (style != null) s.fit = style.fit; addView(s); } requestLayout(); }
    void setBitmap(android.graphics.Bitmap b) { bmp = b; invalidate(); }
    void glView(int w, int h, boolean opaque) {
        gw = w; gh = h; if (tv != null) { tv.setOpaque(opaque); if (tv.getSurfaceTexture() != null) tv.getSurfaceTexture().setDefaultBufferSize(w, h); return; } if (android.os.Build.FINGERPRINT.startsWith("robolectric")) return; tv = new android.view.TextureView(getContext()); tv.setOpaque(opaque); inner = tv;
        tv.setSurfaceTextureListener(new android.view.TextureView.SurfaceTextureListener() {
            private android.view.Surface s; @Override public void onSurfaceTextureAvailable(android.graphics.SurfaceTexture t, int a, int b) { t.setDefaultBufferSize(gw, gh); s = new android.view.Surface(t); host.surface(vid, s); } @Override public void onSurfaceTextureSizeChanged(android.graphics.SurfaceTexture t, int a, int b) { t.setDefaultBufferSize(gw, gh); }
            @Override public boolean onSurfaceTextureDestroyed(android.graphics.SurfaceTexture t) { host.surface(vid, null); if (s != null) s.release(); return true; } @Override public void onSurfaceTextureUpdated(android.graphics.SurfaceTexture t) { if (bmp != null) setBitmap(null); }
        }); host.later(() -> { if (tv.getParent() == null) { addView(tv, 0); requestLayout(); } });
    }
    @Override protected void dispatchDraw(Canvas c) { if (!style.clip) { super.dispatchDraw(c); return; } float[] b = style.border; float d = st.d; RectF in = new RectF(b[3] * d, b[0] * d, getWidth() - b[1] * d, getHeight() - b[2] * d); float[] r = new float[4]; for (int i = 0; i < 4; i++) r[i] = style.radius[i] - b[0]; c.save(); c.clipPath(st.rounded(in, r, 0)); super.dispatchDraw(c); c.restore(); }

    /** Texto de un contenteditable. La persona cambia este texto y el núcleo repite el cambio en el DOM. */
    @SuppressLint("ViewConstructor") static final class Editor extends AppCompatEditText {
        final W2NBox box; boolean quiet; int a = -1, b = -1; private Object[] own = {};
        Editor(W2NBox x) { super(x.getContext()); box = x; setBackground(null); setPadding(0, 0, 0, 0); setMinWidth(0); setMinHeight(0); setMinimumWidth(0); setMinimumHeight(0); setIncludeFontPadding(false); setGravity(Gravity.TOP | Gravity.START); setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES | InputType.TYPE_TEXT_FLAG_AUTO_CORRECT); setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE); setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE);
            addTextChangedListener(new TextWatcher() { private int s, n; private String in; @Override public void beforeTextChanged(CharSequence q, int i, int k, int m) {} @Override public void onTextChanged(CharSequence q, int i, int k, int m) { if (quiet) return; s = i; n = k; in = q.subSequence(i, i + m).toString(); } @Override public void afterTextChanged(Editable e) { if (quiet || in == null) return; String t = in; in = null; a = b = -1; box.host.edit(box.vid, s, n, t); } });
            setOnFocusChangeListener((v, f) -> { if (!box.quiet) box.host.action(box.vid, f ? W2NHost.A_FOCUS : W2NHost.A_BLUR, "", 0); }); }
        @Override protected void onSelectionChanged(int s, int e) { super.onSelectionChanged(s, e); if (box == null || quiet || box.host == null || (s == a && e == b) || box.host.editing) return; a = s; b = e; box.host.later(() -> { if (!quiet && getSelectionStart() == s && getSelectionEnd() == e) box.host.select(box.vid, Math.min(s, e), Math.max(s, e)); }); }
        /** El mismo texto conserva el cursor y la palabra que el teclado compone: solo cambian los atributos. */
        void put(Data.Text t) { quiet = true; Spannable n = box.st.spans(t); Editable e = getText(); if (e.length() == n.length() && plain(e).equals(plain(n))) { for (Object o : own) e.removeSpan(o); for (int i = 0; i < n.length(); i++) if (n.charAt(i) != e.charAt(i)) { int x = getSelectionStart(), y = getSelectionEnd(); e.replace(i, i + 1, String.valueOf(n.charAt(i))); setSelection(x, y); } } else { int at = Math.max(0, getSelectionStart()); setText(n.toString()); e = getText(); setSelection(Math.min(at, e.length())); }
            own = n.getSpans(0, n.length(), Object.class); for (Object o : own) e.setSpan(o, n.getSpanStart(o), n.getSpanEnd(o), n.getSpanFlags(o));
            if (t.runs.length > 0) { Data.Run r = t.runs[0]; setTypeface(box.st.typeface(r.family, r.weight, r.italic)); setTextSize(TypedValue.COMPLEX_UNIT_PX, r.size * box.st.d); setTextColor(box.st.color(r.color)); } setHint(t.hint.isEmpty() ? null : t.hint); if (!t.hintColor.empty()) setHintTextColor(box.st.color(t.hintColor)); setGravity(Gravity.TOP | (t.align == 3 ? Gravity.CENTER_HORIZONTAL : t.align == 2 || t.align == 5 ? Gravity.END : Gravity.START)); quiet = false; }
        static String plain(CharSequence s) { return s.toString().replace('\u00a0', ' '); }
    }
    /** Avisa al núcleo cuando la persona cambia la selección. Espera al final del cambio para enviar un solo aviso. */
    static void selected(TextView v, int a, int b) { android.view.ViewParent p = v.getParent(); while (p != null && !(p instanceof W2NBox)) p = p.getParent(); if (p == null) return; W2NBox x = (W2NBox) p; if (x.quiet || a < 0) return; x.host.later(() -> { if (v.getSelectionStart() == a && v.getSelectionEnd() == b) x.host.select(x.vid, Math.min(a, b), Math.max(a, b)); }); }
    /** Selección de un texto, un campo o un editor, pedida por el núcleo. */
    void setSelection(int a, int b) { View v = inner instanceof TextInputLayout ? edit(inner) : inner; if (!(v instanceof TextView)) return; TextView t = (TextView) v; if (!(t.getText() instanceof Spannable)) return; int n = t.length(); a = Math.max(0, Math.min(a, n)); b = Math.max(a, Math.min(b, n)); if (t.getSelectionStart() == a && t.getSelectionEnd() == b) return; if (t instanceof Editor) { ((Editor) t).a = a; ((Editor) t).b = b; } if (kind == TEXT && a == b) android.text.Selection.removeSelection((Spannable) t.getText()); else android.text.Selection.setSelection((Spannable) t.getText(), a, b); }
    void setText(Data.Text t) { text = t; if (kind == EDITOR) { ((Editor) inner).put(t); requestLayout(); return; } TextView v = (TextView) inner; v.setTextIsSelectable(t.selectable && !(t.ellipsis && !t.wrap));  /* Android no pone «…» en un texto seleccionable */ v.setFallbackLineSpacing(Styler.fallbacks(t)); int o = st.overflow(t); v.setPadding(0, o, 0, o); v.setGravity(t.align == 3 ? Gravity.CENTER_HORIZONTAL : t.align == 2 || t.align == 5 ? Gravity.END : Gravity.START); if (t.ellipsis && !t.wrap) { v.setMaxLines(1); v.setEllipsize(android.text.TextUtils.TruncateAt.END); } else { v.setMaxLines(Integer.MAX_VALUE); v.setEllipsize(null); } v.setText(st.spans(t), TextView.BufferType.SPANNABLE); if (!t.sel.empty()) v.setHighlightColor(st.color(t.sel)); many = null; for (Data.Run r : t.runs) if (r.shadow.length > 1) many = new java.util.ArrayList<>(); if (many != null) { int n = 0; for (Data.Run r : t.runs) n = Math.max(n, r.shadow.length); for (int i = n - 1; i >= 0; i--) many.add(st.shadowLayer(t, i)); } requestLayout(); }
    private java.util.List<CharSequence> many;  // varias sombras: una capa de texto por sombra, de atrás hacia delante
    void shadows(Canvas c) { if (many == null) return; int[] q = innerRect(); c.save(); c.translate(q[0], q[1]); for (int k = 0; k < many.size(); k++) { int i = many.size() - 1 - k; Data.Shadow h = null; for (Data.Run r : text.runs) if (h == null && i < r.shadow.length) h = r.shadow[i]; c.save(); c.translate(h.x * st.d, h.y * st.d); st.layout(many.get(k), text, q[2]).draw(c); c.restore(); } c.restore(); }
    int hitText(float px, float py) { TextView v = (TextView) inner; Layout l = v.getLayout(); if (l == null) return -1; int X = st.px(px), Y = st.px(py); if (Y < 0 || Y >= l.getHeight()) return -1; int ln = l.getLineForVertical(Y); if (X < l.getLineLeft(ln) || X > l.getLineRight(ln)) return -1; int o = l.getOffsetForHorizontal(ln, X); if (o > 0 && l.getPrimaryHorizontal(o) > X) o--; Styler.RunSpan[] s = ((Spanned) v.getText()).getSpans(o, o, Styler.RunSpan.class); for (Styler.RunSpan q : s) if (((Spanned) v.getText()).getSpanEnd(q) > o) return q.index; return s.length > 0 ? s[s.length - 1].index : -1; }
    void setImage(byte[] b) { ((ImageView) inner).setImageBitmap(b.length == 0 ? null : BitmapFactory.decodeByteArray(b, 0, b.length)); }

    // ================================================================ controles de Material 3
    static boolean themed(int kind) { return kind == CHECK || kind == RADIO || kind == SWITCH || kind == SLIDER || kind == PROGRESS; }
    /** El mismo tema, claro u oscuro según el fondo que el control tiene debajo. Con el tema equivocado, el borde de una casilla no se ve. */
    private static Context theme(Context c, boolean dark) {
        int now = c.getResources().getConfiguration().uiMode; if (((now & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES) == dark) return c;
        Configuration k = new Configuration(); k.fontScale = 0; k.uiMode = now & ~Configuration.UI_MODE_NIGHT_MASK | (dark ? Configuration.UI_MODE_NIGHT_YES : Configuration.UI_MODE_NIGHT_NO); android.view.ContextThemeWrapper w = new android.view.ContextThemeWrapper(c, com.google.android.material.R.style.Theme_Material3_DayNight_NoActionBar); w.applyOverrideConfiguration(k); return w;
    }
    static View make(Context c, Data.Control s) {
        if (themed(s.kind)) c = theme(c, s.dark);
        switch (s.kind) {
            case BUTTON: return s.natural ? new MaterialButton(c) : new AppCompatButton(c);
            case FIELD: case AREA: { if (!s.natural) return new AppCompatEditText(c) { @Override protected void onSelectionChanged(int a, int b) { super.onSelectionChanged(a, b); selected(this, a, b); } }; TextInputLayout l = new TextInputLayout(c, null, com.google.android.material.R.attr.textInputOutlinedStyle); l.addView(new TextInputEditText(l.getContext()) { @Override protected void onSelectionChanged(int a, int b) { super.onSelectionChanged(a, b); selected(this, a, b); } }, new android.widget.LinearLayout.LayoutParams(-1, -1)); return l; }
            case CHECK: return new MaterialCheckBox(c); case RADIO: return new MaterialRadioButton(c); case SWITCH: return new MaterialSwitch(c);
            case SELECT: if (!s.natural) { AppCompatTextView v = new AppCompatTextView(c); v.setSingleLine(true); v.setEllipsize(android.text.TextUtils.TruncateAt.END); v.setGravity(Gravity.CENTER_VERTICAL); v.setClickable(true); return v; }  // con fondo o borde del autor: texto y flecha, con el menú del sistema
                { TextInputLayout l = new TextInputLayout(c, null, com.google.android.material.R.attr.textInputOutlinedExposedDropdownMenuStyle); MaterialAutoCompleteTextView a = new MaterialAutoCompleteTextView(l.getContext()); a.setInputType(InputType.TYPE_NULL); l.addView(a, new android.widget.LinearLayout.LayoutParams(-1, -2)); return l; }
            case SLIDER: return new Slider(c); default: return new LinearProgressIndicator(c);
        }
    }
    static EditText edit(View v) { return v instanceof TextInputLayout ? ((TextInputLayout) v).getEditText() : (EditText) v; }
    static void configure(View v, Data.Control s, Styler st) {
        v.setEnabled(s.enabled); boolean tint = s.tint.sys != 5; ColorStateList tl = tint ? ColorStateList.valueOf(st.color(s.tint)) : null; android.graphics.Typeface tf = st.typeface(s.family, s.weight, s.italic);
        switch (s.kind) {
            case BUTTON: { TextView b = (TextView) v; if (!s.natural) { b.setText(""); b.setBackground(null); b.setMinWidth(0); b.setMinimumWidth(0); b.setMinHeight(0); b.setMinimumHeight(0); b.setPadding(0, 0, 0, 0); break; } b.setText(s.text); if (!s.primary) { int[][] on = {{android.R.attr.state_enabled}, {}}; int bg = com.google.android.material.color.MaterialColors.getColor(v, com.google.android.material.R.attr.colorSecondaryContainer), fg = com.google.android.material.color.MaterialColors.getColor(v, com.google.android.material.R.attr.colorOnSecondaryContainer), off = com.google.android.material.color.MaterialColors.getColor(v, com.google.android.material.R.attr.colorOnSurface) & 0xFFFFFF; v.setBackgroundTintList(new ColorStateList(on, new int[]{bg, off | 0x1F000000})); b.setTextColor(new ColorStateList(on, new int[]{fg, off | 0x61000000})); }  // variante tonal de Material 3
                if (Math.abs(s.fontSize - 16) > .1f) b.setTextSize(TypedValue.COMPLEX_UNIT_DIP, s.fontSize); if (s.weight != 400) b.setTypeface(tf); if (tl != null) v.setBackgroundTintList(tl); break; }
            case FIELD: case AREA: {
                EditText e = edit(v); String t = s.type; int in = s.kind == AREA ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES : t.equals("password") ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD : t.equals("email") ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS : t.equals("number") ? InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL | InputType.TYPE_NUMBER_FLAG_SIGNED : t.equals("tel") ? InputType.TYPE_CLASS_PHONE : t.equals("url") ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES;
                if (e.getInputType() != in) e.setInputType(in); e.setTypeface(tf); e.setTextSize(TypedValue.COMPLEX_UNIT_DIP, s.fontSize); if (s.color.sys != 9) e.setTextColor(st.color(s.color)); if (v instanceof TextInputLayout) { ((TextInputLayout) v).setHint(s.placeholder); } else { e.setHint(s.placeholder); e.setHintTextColor(st.color(s.hint)); e.setBackground(null); e.setPadding(0, 0, 0, 0); e.setIncludeFontPadding(false); if (s.kind == AREA) { int extra = s.lineHeight > 0 ? st.px(s.lineHeight) - e.getPaint().getFontMetricsInt(null) : 0; e.setLineSpacing(extra, 1); e.setPadding(0, Math.max(0, extra / 2), 0, 0); } } if (s.kind == AREA) { e.setGravity(Gravity.TOP | Gravity.START); e.setMinLines(s.rows); } else e.setGravity(Gravity.CENTER_VERTICAL | (s.align == 3 ? Gravity.CENTER_HORIZONTAL : s.align == 2 || s.align == 5 ? Gravity.END : Gravity.START)); e.setFocusable(!s.readOnly); e.setFocusableInTouchMode(!s.readOnly); e.setImeOptions(t.equals("search") ? EditorInfo.IME_ACTION_SEARCH : EditorInfo.IME_ACTION_DONE); if (!e.getText().toString().equals(s.text)) { e.setText(s.text); e.setSelection(e.hasFocus() ? e.length() : 0); }  // sin foco se ve el principio del texto, como en los navegadores
                e.setEnabled(s.enabled); break; }
            case CHECK: case RADIO: case SWITCH: { CompoundButton b = (CompoundButton) v; b.setMinimumWidth(0); b.setMinWidth(0); b.setMinimumHeight(0); b.setMinHeight(0); b.setPadding(0, 0, 0, 0); if (b.isChecked() != s.checked) { b.setChecked(s.checked); b.jumpDrawablesToCurrentState(); } if (tl != null) b.setButtonTintList(tl); break; }
            case SELECT: if (!s.natural) { TextView t = (TextView) v; t.setTypeface(tf); t.setTextSize(TypedValue.COMPLEX_UNIT_DIP, s.fontSize); int col = st.color(s.color); t.setTextColor(col); t.setText(s.selected >= 0 && s.selected < s.options.length ? s.options[s.selected] : ""); android.graphics.drawable.Drawable d = androidx.appcompat.content.res.AppCompatResources.getDrawable(v.getContext(), com.google.android.material.R.drawable.mtrl_ic_arrow_drop_down); if (d != null) { d = d.mutate(); int k = st.px(Math.min(24, s.fontSize * 1.4f)); d.setBounds(0, 0, k, k); d.setTint(col); t.setCompoundDrawablesRelative(null, null, d, null); } break; }
                { MaterialAutoCompleteTextView a = (MaterialAutoCompleteTextView) edit(v); a.setTextSize(TypedValue.COMPLEX_UNIT_DIP, s.fontSize); a.setAdapter(new ArrayAdapter<String>(v.getContext(), android.R.layout.simple_list_item_1, s.options) { @Override public boolean isEnabled(int i) { return !s.off[i]; } @Override public boolean areAllItemsEnabled() { return false; } }); a.setText(s.selected >= 0 && s.selected < s.options.length ? s.options[s.selected] : "", false); a.setEnabled(s.enabled); break; }
            case SLIDER: { Slider q = (Slider) v; float max = Math.max(s.max, s.min + 1e-3f), step = s.step; q.setStepSize(0); q.setValue(Math.max(Math.min(q.getValue(), q.getValueTo()), q.getValueFrom())); if (s.min < q.getValueTo()) { q.setValueFrom(s.min); q.setValueTo(max); } else { q.setValueTo(max); q.setValueFrom(s.min); } float n = step > 0 ? Math.round((s.value - s.min) / step) * step + s.min : s.value; q.setValue(Math.max(s.min, Math.min(max, n))); q.setLabelBehavior(com.google.android.material.slider.LabelFormatter.LABEL_GONE); if (tl != null) { q.setTrackActiveTintList(tl); q.setThumbTintList(tl); q.setTrackInactiveTintList(tl.withAlpha(61)); } break; }  // la pista inactiva usa el mismo color al 24 %: se ve bien sobre fondos claros y oscuros
            default: { LinearProgressIndicator p = (LinearProgressIndicator) v; if (p.isIndeterminate() != s.indeterminate) p.setIndeterminate(s.indeterminate); if (!s.indeterminate) { p.setMax(1000); p.setProgressCompat(Math.round((s.value - s.min) / Math.max(1e-6f, s.max - s.min) * 1000), false); } if (tint) p.setIndicatorColor(st.color(s.tint)); }
        }
    }
    static byte[] measure(Context c, Data.Control s, Styler st) {
        View v = make(c, s); configure(v, s, st); int un = MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED); float fw = s.cols * s.fontSize * .55f + (s.natural ? 32 : 0); boolean sized = s.kind == FIELD || s.kind == AREA; v.setLayoutParams(new LayoutParams(-2, -2)); v.measure(sized ? ex(st.px(fw)) : un, un); float W = v.getMeasuredWidth() / st.d, H = v.getMeasuredHeight() / st.d; if (s.kind == SLIDER) W = 160; if (s.kind == PROGRESS) W = 200; if (s.kind == SELECT && !s.natural) { TextView t = (TextView) v; float m = 0; for (String o : s.options) m = Math.max(m, t.getPaint().measureText(o)); W = m / st.d + Math.min(24, s.fontSize * 1.4f); } else if (s.kind == SELECT) { float m = 0; for (String o : s.options) m = Math.max(m, new android.text.TextPaint(edit(v).getPaint()).measureText(o)); W = m / st.d + 72; v.measure(ex(st.px(W)), un); H = v.getMeasuredHeight() / st.d; }
        float base = H * .72f; if (v instanceof TextInputLayout || v instanceof TextView) { v.layout(0, 0, v.getMeasuredWidth(), v.getMeasuredHeight()); int b = v.getBaseline(); if (b > 0) base = b / st.d; } return new Data.Writer().f((float) Math.ceil(W)).f((float) Math.ceil(H)).f(base).done();
    }
    /** El deslizador de Material mide 44 dp de alto. En una caja más baja taparía lo que tiene debajo. */
    private void fitSlider() { if (kind != SLIDER || inner == null || h <= 0) return; Slider q = (Slider) inner; float k = Math.max(8, Math.min(44, h)); q.setThumbHeight(st.px(k)); q.setTrackHeight(st.px(k * 16 / 44)); }
    void setControl(Data.Control s) {
        if (inner != null && themed(kind) && ctl != null && ctl.dark != s.dark) { removeView(inner); inner = null; }
        ctl = s; quiet = true; boolean first = inner == null; if (first) { inner = make(getContext(), s); addView(inner, 0); } configure(inner, s, st); fitSlider(); if (first) wire(); quiet = false; requestLayout();
    }
    @SuppressLint("ClickableViewAccessibility") private void wire() {
        switch (kind) {
            case BUTTON: inner.setOnClickListener(v -> host.action(vid, W2NHost.A_CLICK, "", 0)); break;
            case FIELD: case AREA: { EditText e = edit(inner); e.addTextChangedListener(new TextWatcher() { @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {} @Override public void onTextChanged(CharSequence s, int a, int b, int c) {} @Override public void afterTextChanged(Editable s) { if (quiet) return; ctl.text = s.toString(); host.action(vid, W2NHost.A_INPUT, ctl.text, 0); } }); e.setOnFocusChangeListener((v, f) -> { if (quiet) return; if (f) host.action(vid, W2NHost.A_FOCUS, "", 0); else { host.action(vid, W2NHost.A_CHANGE, "", 0); host.action(vid, W2NHost.A_BLUR, "", 0); } }); if (kind == FIELD) e.setOnEditorActionListener((v, id, k) -> { if (k != null && k.getAction() != android.view.KeyEvent.ACTION_DOWN) return true; if (!host.key("keydown", "Enter")) host.action(vid, W2NHost.A_SUBMIT, "", 0); return true; }); break; }
            case CHECK: case RADIO: case SWITCH: ((CompoundButton) inner).setOnCheckedChangeListener((b, on) -> { if (!quiet) host.action(vid, W2NHost.A_TOGGLE, "", on ? 1 : 0); }); break;
            case SELECT: if (!ctl.natural) { inner.setOnClickListener(v -> { androidx.appcompat.widget.PopupMenu m = new androidx.appcompat.widget.PopupMenu(getContext(), v); for (int i = 0; i < ctl.options.length; i++) m.getMenu().add(0, i, i, ctl.options[i]).setEnabled(!ctl.off[i]).setCheckable(true).setChecked(i == ctl.selected); m.setOnMenuItemClickListener(i -> { host.action(vid, W2NHost.A_SELECT, "", i.getItemId()); return true; }); m.show(); }); break; } ((MaterialAutoCompleteTextView) edit(inner)).setOnItemClickListener((a, v, i, id) -> host.action(vid, W2NHost.A_SELECT, "", i)); break;
            case SLIDER: { Slider s = (Slider) inner; s.addOnChangeListener((q, v, user) -> { if (user) host.action(vid, W2NHost.A_SLIDE, "", v); }); s.addOnSliderTouchListener(new Slider.OnSliderTouchListener() { @Override public void onStartTrackingTouch(Slider q) {} @Override public void onStopTrackingTouch(Slider q) { host.action(vid, W2NHost.A_CHANGE, "", 0); } }); break; }
            default:
        }
    }
    // ================================================================ tabla: TableLayout del sistema con filas que responden al toque
    static View makeTable(Context c, Data.Table t, Styler st, java.util.function.IntConsumer click) {
        TableLayout l = new TableLayout(c); l.setStretchAllColumns(true); l.setShrinkAllColumns(true); TypedValue rp = new TypedValue(); c.getTheme().resolveAttribute(android.R.attr.selectableItemBackground, rp, true);
        for (int i = t.header.length > 0 ? -1 : 0; i < t.rows.length; i++) { boolean hd = i < 0; String[] q = hd ? t.header : t.rows[i]; TableRow r = new TableRow(c); r.setMinimumHeight(st.px(hd ? 48 : 52)); r.setGravity(Gravity.CENTER_VERTICAL); for (String s : q) { AppCompatTextView v = new AppCompatTextView(c); v.setText(s); v.setTextAppearance(hd ? com.google.android.material.R.style.TextAppearance_Material3_TitleSmall : com.google.android.material.R.style.TextAppearance_Material3_BodyMedium); v.setPadding(st.px(16), st.px(4), st.px(16), st.px(4)); r.addView(v); } if (!hd && click != null) { int k = i; r.setBackgroundResource(rp.resourceId); r.setOnClickListener(v -> click.accept(k)); } l.addView(r); View line = new View(c); Data.Paint2 sep = new Data.Paint2(); sep.sys = 6; line.setBackgroundColor(st.color(sep)); l.addView(line, new TableLayout.LayoutParams(-1, st.px(1))); } return l;
    }
    static byte[] measureTable(Context c, Data.Table t, float w, Styler st) { View v = makeTable(c, t, st, null); int un = MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED); v.measure(w > 0 ? ex(st.px(w)) : un, un); return new Data.Writer().f(w > 0 ? w : v.getMeasuredWidth() / st.d).f(v.getMeasuredHeight() / st.d).f(0).done(); }
    void setTable(Data.Table t) { table = t; if (inner != null) removeView(inner); inner = makeTable(getContext(), t, st, i -> host.action(vid, W2NHost.A_ROW, "", i)); addView(inner, 0); }
}
