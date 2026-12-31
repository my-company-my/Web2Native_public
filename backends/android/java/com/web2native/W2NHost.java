package com.web2native;

import android.Manifest;
import android.app.Activity;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.BitmapFactory;
import android.graphics.Matrix;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.FileObserver;
import android.os.Handler;
import android.os.Looper;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.util.Log;
import android.util.SparseArray;
import android.view.Choreographer;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.inputmethod.InputMethodManager;
import android.webkit.MimeTypeMap;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.Toast;
import androidx.core.app.NotificationCompat;
import androidx.core.widget.NestedScrollView;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;

/**
 * Ejecuta una app de Web2Native dentro de cualquier pantalla.
 * El motor (C++) llama a {@link #call}; los eventos vuelven por los métodos native*.
 */
public class W2NHost extends FrameLayout {
    static final int A_CLICK = 0, A_INPUT = 1, A_CHANGE = 2, A_TOGGLE = 3, A_SELECT = 4, A_SLIDE = 5, A_SUBMIT = 6, A_FOCUS = 7, A_BLUR = 8, A_ROW = 9, A_SCROLL = 10;
    /** Las pruebas en un PC cargan otra biblioteca antes de usar la clase. */
    static { if (System.getProperty("w2n.lib") != null) System.load(System.getProperty("w2n.lib")); else System.loadLibrary("web2native"); }

    final Styler st; final HashMap<Integer, W2NBox> boxes = new HashMap<>(); private final Handler ui = new Handler(Looper.getMainLooper()); private long eng; private boolean frame, starting; private byte[] pack; private String dir, page; private final List<FileObserver> watch = new ArrayList<>();
    private final Painter painter; private int req; private Data.Reader pendingSave; private String saveName;
    public W2NHost(Context c) { super(c); st = new Styler(c); painter = new Painter(st); setClipChildren(false); setFocusableInTouchMode(true); }

    // Vistas con backdrop-filter. Antes de dibujar se vuelve a leer lo que tienen detrás; solo se redibujan si cambió.
    final java.util.LinkedHashSet<W2NBox> backs = new java.util.LinkedHashSet<>(); private boolean watching;
    void backdrop(W2NBox v, boolean on) { if (!on) { if (backs.remove(v)) v.back = null; return; } backs.add(v); if (watching) return; watching = true; getViewTreeObserver().addOnPreDrawListener(new android.view.ViewTreeObserver.OnPreDrawListener() { @Override public boolean onPreDraw() { if (backs.isEmpty()) { watching = false; getViewTreeObserver().removeOnPreDrawListener(this); return true; } for (W2NBox b : backs) { android.graphics.Bitmap n = Effects.behind(W2NHost.this, b); if (n != null && (b.back == null || !b.back.sameAs(n))) { b.back = n; b.invalidate(); } } return true; } }); }
    /** Abre un .w2n en memoria (assets/app.w2n). page puede ser null. */
    public void open(byte[] w2n, String page) { pack = w2n; this.page = page; if (getWidth() > 0) start(); }
    /** Abre una carpeta con HTML sin compilar. */
    public void openFolder(String path, String page) { dir = path; this.page = page; if (getWidth() > 0) start(); }
    private void start() { if (eng != 0 || starting || (pack == null && dir == null)) return; starting = true; try { eng = nativeCreate(pack, dir, page == null ? "" : page); } finally { starting = false; } }
    public void close() { if (eng != 0) { long e = eng; eng = 0; nativeDestroy(e); if (sys != null) { sys.destroy(); sys = null; } } ui.removeCallbacksAndMessages(null); for (FileObserver f : watch) f.stopWatching(); }
    /** Vuelve a la página anterior. Devuelve false si no hay historial. */
    public boolean back() { return eng != 0 && nativeBack(eng); }
    /** Ejecuta JavaScript. Devuelve null si no hubo error. */
    public String eval(String js) { return eng == 0 ? "la app no está abierta" : nativeEval(eng, js); }
    /** Vista nativa del elemento con ese id, o null. */
    public View viewForElementId(String id) { W2NBox b = eng == 0 ? null : boxes.get(nativeViewId(eng, id)); return b == null ? null : b.inner != null && b.kind != W2NBox.SCROLL ? b.inner : b; }

    // ================================================================ eventos
    void action(int id, int a, String s, double n) { if (eng != 0) nativeAction(eng, id, a, s, n); }
    boolean key(String t, String k) { return eng != 0 && nativeKey(eng, t, k, 0); }
    /** Llega desde un hilo de trabajo de C++. */
    void wake() { ui.post(() -> { if (eng != 0) nativeWake(eng); }); }
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { super.onSizeChanged(w, h, ow, oh); post(() -> { if (eng == 0) start(); else nativeResize(eng); requestLayout(); }); }  // fuera del pase de layout: crear vistas dentro de él descarta sus peticiones de medida
    @Override protected void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); if (eng != 0) nativeResize(eng); }
    @Override protected void onLayout(boolean c, int l, int t, int r, int b) { for (int i = 0; i < getChildCount(); i++) ((W2NBox) getChildAt(i)).place(0, 0); }
    @Override protected void onMeasure(int a, int b) { setMeasuredDimension(MeasureSpec.getSize(a), MeasureSpec.getSize(b)); for (int i = 0; i < getChildCount(); i++) ((W2NBox) getChildAt(i)).measureSelf(); }
    /** Dedo, lápiz o ratón que está sobre la pantalla. */
    private static final class Ptr { W2NBox b; float x0, y0; int kind, button, touch, clicks = 1, buttons; boolean moved, page, gone; }  // page: la página maneja el gesto. gone: lo maneja el sistema (desplazamiento)
    private final SparseArray<Ptr> ptrs = new SparseArray<>(); private boolean own; private long lastUp; private float lastX, lastY; private int lastClicks;
    /**
     * Envía los toques a la página y decide quién maneja cada gesto, igual que un navegador: el desplazamiento nativo gana si touch-action lo permite
     * y la página no canceló touchstart o touchmove. En ese caso la página recibe pointercancel.
     */
    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        int a = e.getActionMasked(), i = e.getActionIndex(); if (eng == 0) return super.dispatchTouchEvent(e); if (a == MotionEvent.ACTION_DOWN) { ptrs.clear(); own = false; }
        if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) {
            Ptr p = new Ptr(); p.x0 = e.getX(i); p.y0 = e.getY(i); float[] l = {0, 0}; p.b = find(this, p.x0, p.y0, l); if (a == MotionEvent.ACTION_DOWN) aim(p.b, p.x0, p.y0); int tt = e.getToolType(i); p.kind = tt == MotionEvent.TOOL_TYPE_MOUSE ? 0 : tt == MotionEvent.TOOL_TYPE_STYLUS ? 2 : 1; p.buttons = p.kind == 0 ? buttons(e) : 1; p.button = p.buttons == 2 ? 2 : p.buttons == 4 ? 1 : 0; int id = e.getPointerId(i); ptrs.put(id, p); boolean near = Math.hypot(p.x0 - lastX, p.y0 - lastY) < st.px(24); p.clicks = near && e.getEventTime() - lastUp < ViewConfiguration.getDoubleTapTimeout() ? lastClicks + 1 : 1;
            boolean stop = send("down", p, id, e, i); p.touch = p.b == null ? 0 : nativeTouchMode(eng, p.b.vid); boolean ctl = p.b != null && (p.b.ctl != null || p.b.kind == W2NBox.TABLE); if (p.kind == 0 || p.touch == 1 || stop) { p.page = true; if (!ctl && a == MotionEvent.ACTION_DOWN) own = true; else if (ctl) hold(p.b); } if (p.button == 2) send("contextmenu", p, id, e, i); else if (p.kind == 1 && !ctl) { float x = p.x0, y = p.y0; ui.postDelayed(() -> { if (eng != 0 && ptrs.get(id) == p && !p.moved && !p.gone) { float[] q = local(p.b, x, y); if (nativePointer(eng, "contextmenu", p.b == null ? 0 : p.b.vid, q[0], q[1], x / st.d, y / st.d, 2, id, 1, 0, 0, 0, 1)) p.clicks = 0; } }, ViewConfiguration.getLongPressTimeout()); }
        } else if (a == MotionEvent.ACTION_MOVE) for (int k = 0; k < e.getPointerCount(); k++) {
            int id = e.getPointerId(k); Ptr p = ptrs.get(id); if (p == null || p.gone) continue; float dx = e.getX(k) - p.x0, dy = e.getY(k) - p.y0; boolean far = Math.hypot(dx, dy) > ViewConfiguration.get(getContext()).getScaledTouchSlop(); if (!p.moved && !far && !p.page) continue; boolean first = far && !p.moved; if (far) { p.moved = true; if (p.kind == 1) p.clicks = 0; }
            if (send("move", p, id, e, k)) takeOver(p, e); else if (first && !p.page) { boolean ver = Math.abs(dy) > Math.abs(dx); boolean ok = p.touch == 0 || p.touch == (ver ? 2 : 3); if (ok && scrolls(p.b, ver, ver ? -dy : -dx)) { p.gone = true; send("cancel", p, id, e, k); } else takeOver(p, e); }
        } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_POINTER_UP) {
            int id = e.getPointerId(i); Ptr p = ptrs.get(id); if (p != null && !p.gone) { if (p.clicks > 0) { lastUp = e.getEventTime(); lastX = p.x0; lastY = p.y0; lastClicks = p.clicks; } p.buttons = 0; send("up", p, id, e, i); if (own && p.b != null && p.b.kind == W2NBox.BUTTON && p.b.ctl.enabled && !p.moved && eng != 0) action(p.b.vid, A_CLICK, "", 0); } ptrs.remove(id);  // con el gesto en manos de la página, el botón no recibe el toque
        } else if (a == MotionEvent.ACTION_CANCEL) { for (int k = 0; k < e.getPointerCount(); k++) { int id = e.getPointerId(k); Ptr p = ptrs.get(id); if (p != null && !p.gone) { p.gone = true; send("cancel", p, id, e, k); } } ptrs.clear(); }
        boolean r = own || pass(e); if (a == MotionEvent.ACTION_DOWN && !own && ptrs.size() > 0 && ptrs.valueAt(0).page) hold(ptrs.valueAt(0).b);  // Android olvida el aviso de hold al repartir ACTION_DOWN
        if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) jumps.clear(); return r || a == MotionEvent.ACTION_DOWN;
    }
    /**
     * Android solo entrega un toque a los hijos si está dentro de los límites del padre, pero en CSS un hijo puede salirse de él (o el padre medir 0).
     * jumps guarda, para el último padre que sí contiene el punto, la siguiente vista de la cadena que lo contiene. Los padres con desplazamiento siguen viendo el gesto.
     */
    private final HashMap<View, View> jumps = new HashMap<>();
    private static ArrayList<View> chain(View v, View top) { ArrayList<View> l = new ArrayList<>(); while (v != null && v != top) { l.add(0, v); v = v.getParent() instanceof View ? (View) v.getParent() : null; } return v == null ? null : l; }
    private void aim(View b, float x, float y) {
        jumps.clear(); ArrayList<View> l = b == null ? null : chain(b, this); if (l == null) return; float[] p = {x, y}; View from = null;
        for (View v : l) { View g = (View) v.getParent(); p[0] += g.getScrollX() - v.getLeft(); p[1] += g.getScrollY() - v.getTop(); Matrix m = new Matrix(); if (!v.getMatrix().isIdentity() && v.getMatrix().invert(m)) m.mapPoints(p); boolean in = p[0] >= 0 && p[1] >= 0 && p[0] < v.getWidth() && p[1] < v.getHeight(); if (!in && from == null) from = g; else if (in && from != null) { jumps.put(from, v); from = null; } }
    }
    /** Entrega el toque a la vista que se sale de g. null: no hay ninguna, o no lo quiso; sigue el reparto normal. */
    Boolean jump(View g, MotionEvent e) {
        View n = jumps.get(g); if (n == null) return null; ArrayList<View> l = chain(n, g); if (l == null) { jumps.remove(g); return null; } MotionEvent c = MotionEvent.obtain(e);
        for (View v : l) { View q = (View) v.getParent(); c.offsetLocation(q.getScrollX() - v.getLeft(), q.getScrollY() - v.getTop()); Matrix m = new Matrix(); if (!v.getMatrix().isIdentity() && v.getMatrix().invert(m)) c.transform(m); }
        boolean r = n.dispatchTouchEvent(c); c.recycle(); if (!r && e.getActionMasked() == MotionEvent.ACTION_DOWN) { jumps.remove(g); return null; } return r;
    }
    private boolean pass(MotionEvent e) { Boolean r = jump(this, e); return r != null ? r : super.dispatchTouchEvent(e); }
    private void takeOver(Ptr p, MotionEvent e) { p.page = true; boolean ctl = p.b != null && (p.b.ctl != null || p.b.kind == W2NBox.TABLE); if (ctl) { hold(p.b); return; } if (own || e.getPointerCount() > 1) return; own = true; MotionEvent c = MotionEvent.obtain(e); c.setAction(MotionEvent.ACTION_CANCEL); pass(c); c.recycle(); }
    private static void hold(View v) { if (v.getParent() != null) v.getParent().requestDisallowInterceptTouchEvent(true); }
    private static int buttons(MotionEvent e) { int b = e.getButtonState(); return b == 0 ? 1 : b & 7; }
    private static int mods(int m) { return ((m & KeyEvent.META_SHIFT_ON) != 0 ? 1 : 0) | ((m & KeyEvent.META_CTRL_ON) != 0 ? 2 : 0) | ((m & KeyEvent.META_ALT_ON) != 0 ? 4 : 0) | ((m & KeyEvent.META_META_ON) != 0 ? 8 : 0); }
    private boolean send(String t, Ptr p, int id, MotionEvent e, int i) { if (eng == 0) return false; float x = e.getX(i), y = e.getY(i); W2NBox b = p.b != null && boxes.get(p.b.vid) == p.b ? p.b : null; float[] q = local(b, x, y); return nativePointer(eng, t, b == null ? 0 : b.vid, q[0], q[1], x / st.d, y / st.d, p.button, p.kind == 0 ? 1 : id + 2, p.kind, p.buttons, mods(e.getMetaState()), e.getPressure(i), p.clicks); }
    /** Punto de la ventana en las coordenadas de una caja, en dp. */
    private float[] local(View b, float x, float y) { float[] p = {x, y}; if (b == null) return p; ArrayList<View> up = new ArrayList<>(); for (View v = b; v != this && v != null; v = (View) v.getParent()) up.add(v); for (int i = up.size(); i-- > 0;) { View v = up.get(i), g = (View) v.getParent(); p[0] += g.getScrollX() - v.getLeft(); p[1] += g.getScrollY() - v.getTop(); if (!v.getMatrix().isIdentity()) { Matrix m = new Matrix(); if (v.getMatrix().invert(m)) m.mapPoints(p); } } p[0] /= st.d; p[1] /= st.d; return p; }
    /** true si un scroll que contiene a la caja puede moverse en esa dirección. */
    private boolean scrolls(View b, boolean ver, float d) { for (View v = b; v != null && v != this; v = v.getParent() instanceof View ? (View) v.getParent() : null) if (v instanceof W2NBox && ((W2NBox) v).kind == W2NBox.SCROLL) { W2NBox s = (W2NBox) v; View n = ver ? s.inner : ((ViewGroup) s.inner).getChildAt(0); if ((ver ? s.style.scrollY && n.canScrollVertically(d > 0 ? 1 : -1) : s.style.scrollX && n.canScrollHorizontally(d > 0 ? 1 : -1))) return true; } else if (v instanceof W2NBox && ((W2NBox) v).ctl != null) return true; return false; }
    /** Ratón: movimiento sin botón y rueda. */
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (sys != null && sys.pads.motion(e)) return true; int a = e.getActionMasked(); if (eng == 0 || !e.isFromSource(InputDevice.SOURCE_CLASS_POINTER)) return super.dispatchGenericMotionEvent(e); float x = e.getX(), y = e.getY(); float[] l = {0, 0}; W2NBox b = find(this, x, y, l); int v = b == null ? 0 : b.vid; float wx = x / st.d, wy = y / st.d;
        if (a == MotionEvent.ACTION_SCROLL && nativeWheel(eng, v, l[0] / st.d, l[1] / st.d, wx, wy, e.getAxisValue(MotionEvent.AXIS_HSCROLL) * 64, -e.getAxisValue(MotionEvent.AXIS_VSCROLL) * 64, mods(e.getMetaState()))) return true;
        if (a == MotionEvent.ACTION_HOVER_MOVE || a == MotionEvent.ACTION_HOVER_ENTER || a == MotionEvent.ACTION_HOVER_EXIT) nativePointer(eng, a == MotionEvent.ACTION_HOVER_EXIT ? "leave" : "move", v, l[0] / st.d, l[1] / st.d, wx, wy, 0, 1, 0, 0, mods(e.getMetaState()), 0, 1); return super.dispatchGenericMotionEvent(e);
    }
    /** Teclado físico. El texto de los campos lo maneja el sistema, salvo que la página cancele la tecla. */
    @Override public boolean dispatchKeyEvent(KeyEvent e) { if (sys != null && sys.pads.key(e)) return true; if (e.getKeyCode() == KeyEvent.KEYCODE_BACK || e.getAction() == KeyEvent.ACTION_MULTIPLE) return super.dispatchKeyEvent(e); String k = keyName(e); boolean field = findFocus() instanceof EditText; if (k != null && eng != 0 && !(field && k.equals("Enter")) && nativeKey(eng, e.getAction() == KeyEvent.ACTION_DOWN ? "keydown" : "keyup", k, mods(e.getMetaState()))) return true; return super.dispatchKeyEvent(e); }
    private static String keyName(KeyEvent e) {
        switch (e.getKeyCode()) { case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_NUMPAD_ENTER: return "Enter"; case KeyEvent.KEYCODE_ESCAPE: return "Escape"; case KeyEvent.KEYCODE_TAB: return "Tab"; case KeyEvent.KEYCODE_DEL: return "Backspace"; case KeyEvent.KEYCODE_FORWARD_DEL: return "Delete"; case KeyEvent.KEYCODE_DPAD_UP: return "ArrowUp"; case KeyEvent.KEYCODE_DPAD_DOWN: return "ArrowDown"; case KeyEvent.KEYCODE_DPAD_LEFT: return "ArrowLeft"; case KeyEvent.KEYCODE_DPAD_RIGHT: return "ArrowRight"; case KeyEvent.KEYCODE_MOVE_HOME: return "Home"; case KeyEvent.KEYCODE_MOVE_END: return "End"; case KeyEvent.KEYCODE_PAGE_UP: return "PageUp"; case KeyEvent.KEYCODE_PAGE_DOWN: return "PageDown"; case KeyEvent.KEYCODE_SHIFT_LEFT: case KeyEvent.KEYCODE_SHIFT_RIGHT: return "Shift"; case KeyEvent.KEYCODE_CTRL_LEFT: case KeyEvent.KEYCODE_CTRL_RIGHT: return "Control"; case KeyEvent.KEYCODE_ALT_LEFT: case KeyEvent.KEYCODE_ALT_RIGHT: return "Alt"; default: }
        int c = e.getKeyCode(); if (c >= KeyEvent.KEYCODE_F1 && c <= KeyEvent.KEYCODE_F12) return "F" + (c - KeyEvent.KEYCODE_F1 + 1); int u = e.getUnicodeChar(e.getMetaState() & ~KeyEvent.META_CTRL_MASK); return u > 32 || u == ' ' ? new String(Character.toChars(u)) : null;
    }
    @Override protected void onWindowVisibilityChanged(int v) { super.onWindowVisibilityChanged(v); if (eng != 0) nativeVisibility(eng, v == VISIBLE); }
    void surface(int id, Surface s) { if (eng != 0) nativeSurface(eng, id, s); }
    boolean editing;  // el núcleo repite en el DOM un cambio de un editor
    void edit(int id, int at, int removed, String t) { if (eng == 0) return; editing = true; try { nativeEdit(eng, id, at, removed, t); } finally { editing = false; } } void select(int id, int a, int b) { if (eng != 0) nativeSelect(eng, id, a, b); }
    void later(Runnable r) { ui.post(() -> { if (eng != 0) r.run(); }); }
    /** Caja más profunda bajo un punto; respeta scroll, transformaciones y pointer-events. */
    private static W2NBox find(ViewGroup g, float x, float y, float[] out) {
        for (int i = g.getChildCount(); i-- > 0;) { View v = g.getChildAt(i); if (v.getVisibility() != VISIBLE || !(v instanceof ViewGroup)) continue; float[] p = {x + g.getScrollX() - v.getLeft(), y + g.getScrollY() - v.getTop()}; if (!v.getMatrix().isIdentity()) { Matrix m = new Matrix(); if (!v.getMatrix().invert(m)) continue; m.mapPoints(p); }
            W2NBox b = v instanceof W2NBox ? (W2NBox) v : null; boolean in = p[0] >= 0 && p[1] >= 0 && p[0] < (b == null ? v.getWidth() : b.rw()) && p[1] < (b == null ? v.getHeight() : b.rh()); if (!in && (b == null || b.style.clip || b.kind == W2NBox.SCROLL)) continue; W2NBox r = b != null && (b.ctl != null || b.kind == W2NBox.TABLE || b.kind == W2NBox.TEXT && b.kids().getChildCount() < 2) ? null : find((ViewGroup) v, p[0], p[1], out); if (r != null) return r; if (b != null && in && b.style.hit) { out[0] = p[0]; out[1] = p[1]; return b; } } return null;
    }

    // ================================================================ llamadas del motor. El orden de los códigos coincide con jni_backend.cpp
    byte[] call(int op, int id, byte[] data) {
        Data.Reader r = new Data.Reader(data); Context c = getContext(); W2NBox b = id == 0 ? null : boxes.get(id);
        switch (op) {
            case 0: { Configuration k = getResources().getConfiguration(); float anim = Settings.Global.getFloat(c.getContentResolver(), Settings.Global.ANIMATOR_DURATION_SCALE, 1); return new Data.Writer().f(getWidth() / st.d).f(getHeight() / st.d).f(st.d).f(16 * k.fontScale).i((k.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES ? 1 : 0).i(anim == 0 ? 1 : 0).s(k.getLocales().get(0).toLanguageTag()).done(); }
            case 1: boxes.put(id, new W2NBox(this, id, r.i())); return null;
            case 2: { boxes.remove(id); if (b != null) backs.remove(b); if (b != null && b.getParent() != null) ((ViewGroup) b.getParent()).removeView(b); return null; }
            case 3: { if (b == null && id != 0) return null; ViewGroup g = b == null ? this : b.kids(); int n = r.i(); List<View> k = new ArrayList<>(); for (int i = 0; i < n; i++) k.add(boxes.get(r.i())); int at = 0; List<View> cur = new ArrayList<>(); for (int i = 0; i < g.getChildCount(); i++) if (g.getChildAt(i) instanceof W2NBox) cur.add(g.getChildAt(i)); else at++; if (cur.equals(k)) return null; for (View v : cur) if (!k.contains(v)) g.removeView(v); int i = 0; while (i < n && g.getChildAt(at + i) == k.get(i)) i++;
                for (; i < n; i++) { View v = k.get(i); if (v.getParent() == g) g.bringChildToFront(v); else { if (v.getParent() != null) ((ViewGroup) v.getParent()).removeView(v); g.addView(v); } } return null; }  // bringChildToFront reordena sin separar la vista: removeView cancelaría el toque en curso y quitaría el foco
            case 4: b.setFrame(r); return null; case 5: b.setStyle(Data.Style.read(r)); return null; case 6: b.setText(Data.Text.read(r)); return null; case 7: b.setControl(Data.Control.read(r)); return null; case 8: r.s(); b.setImage(r.rest()); return null; case 9: b.setTable(Data.Table.read(r)); return null;
            case 10: b.cw = r.f(); b.ch = r.f(); b.content.requestLayout(); return null;
            case 11: { if (b == null || b.kind != W2NBox.SCROLL) return null; int x = st.px(r.f()), y = st.px(r.f()); boolean s = r.z(); b.toX = x; b.toY = y; NestedScrollView v = (NestedScrollView) b.inner; HorizontalScrollView h = (HorizontalScrollView) v.getChildAt(0); v.post(() -> { if (s) { v.smoothScrollTo(0, y); h.smoothScrollTo(x, 0); } else b.scrollNow(b.toX, b.toY); }); /* si hay varios seguidos, no se avisa una posición intermedia */ return null; }
            case 12: { boolean on = r.z(); if (b == null || b.inner == null) return null; View v = b.kind == W2NBox.FIELD || b.kind == W2NBox.AREA ? W2NBox.edit(b.inner) : b.inner; b.quiet = true; InputMethodManager m = (InputMethodManager) c.getSystemService(Context.INPUT_METHOD_SERVICE); if (on) { v.requestFocus(); if (v instanceof EditText) v.post(() -> m.showSoftInput(v, 0)); } else { requestFocus(); m.hideSoftInputFromWindow(getWindowToken(), 0); } b.quiet = false; return null; }
            case 13: { float w = r.f(); return st.measure(w, Data.Text.read(r)); } case 14: return W2NBox.measure(c, Data.Control.read(r), st); case 15: { float w = r.f(); return W2NBox.measureTable(c, Data.Table.read(r), w, st); }
            case 16: { r.s(); byte[] d = r.rest(); BitmapFactory.Options o = new BitmapFactory.Options(); o.inJustDecodeBounds = true; BitmapFactory.decodeByteArray(d, 0, d.length, o); return new Data.Writer().f(o.outWidth).f(o.outHeight).done(); }
            case 17: return new Data.Writer().i(b.hitText(r.f(), r.f())).done(); case 18: { Data.Paint2 p = new Data.Paint2(); p.sys = r.i(); return new Data.Writer().i(st.color(p)).done(); }
            case 19: { String f = r.s().toLowerCase(java.util.Locale.ROOT); int w = r.i(); boolean it = r.z(); try { File t = File.createTempFile("font", ".ttf", c.getCacheDir()); try (OutputStream o = new FileOutputStream(t)) { o.write(r.rest()); } Typeface y = Typeface.createFromFile(t); st.fonts.put(f + "\n" + w + "\n" + it, y); } catch (IOException | RuntimeException e) { Log.w("w2n", "fuente no válida: " + f); } return null; }
            case 20: if (!frame) { frame = true; Choreographer.getInstance().postFrameCallback(t -> { frame = false; if (eng != 0) nativeFrame(eng); }); } return null;
            case 21: ui.postDelayed(() -> { if (eng != 0) nativeTimer(eng, id); }, (long) Math.max(0, r.f())); return null;
            case 22: { Activity a = activity(); if (a != null) a.setTitle(r.s()); return null; } case 23: { Activity a = activity(); if (a != null && r.s().equals("close")) a.finish(); return null; }
            case 24: menu.clear(); readMenu(r, menu); if (menuChanged != null) menuChanged.run(); return null; case 25: return alert(r.s(), r.s(), r.s()); case 26: dialog(id, r); return null; case 27: notifyUser(r.s(), r.s()); return null;
            case 28: { ClipData d = ((ClipboardManager) c.getSystemService(Context.CLIPBOARD_SERVICE)).getPrimaryClip(); CharSequence s = d == null || d.getItemCount() == 0 ? "" : d.getItemAt(0).coerceToText(c); return new Data.Writer().s(s.toString()).done(); }
            case 29: ((ClipboardManager) c.getSystemService(Context.CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("", r.s())); return null;
            case 30: try { c.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(r.s()))); } catch (ActivityNotFoundException e) { Toast.makeText(c, "No hay una app para abrir este enlace", Toast.LENGTH_SHORT).show(); } return null;
            case 31: c.startActivity(new Intent(c, W2NActivity.class).putExtra("page", r.s())); return null; case 32: return new Data.Writer().s(c.getFilesDir().getAbsolutePath()).done();
            case 33: { String l = r.s(), m = r.s(); Log.println(l.equals("error") ? Log.ERROR : l.equals("warn") ? Log.WARN : Log.INFO, "w2n", m); return null; }
            case 34: painter.run(data); return null; case 35: return painter.read(id, r.i(), r.i(), r.i(), r.i()); case 36: return painter.measure(data); case 37: return painter.decode(id, data);
            case 38: { Painter.Surface s = painter.all.get(r.i()); if (b != null) b.setBitmap(s == null ? null : s.b); return null; } case 39: if (b != null) b.glView(r.i(), r.i(), r.z()); return null; case 40: return Sound.decode(data);
            case 41: pickColor(r.s()); return null;
            case 42: { String what = r.s(), js = r.s(); byte[] d = r.rest(); if (sys == null) { if (what.equals(".closeAll")) return null; sys = new Sys(this); } return new Data.Writer().i(sys.run(id, what, js, d.length == 0 ? null : d) ? 1 : 0).done(); }
            case 44: { for (W2NBox v : backs) v.invalidate(); return null; }
            case 45: { int s = r.i(), e = r.i(); if (b != null) b.setSelection(s, e); return null; }
            case 43: { Sys.Session s = sys == null ? null : sys.all.get(id); android.graphics.Bitmap m = s instanceof Media.Player ? ((Media.Player) s).frame() : null; if (m == null) return new Data.Writer().i(0).i(0).done(); if (m.getConfig() != android.graphics.Bitmap.Config.ARGB_8888 || !m.isMutable()) m = m.copy(android.graphics.Bitmap.Config.ARGB_8888, true); painter.all.put(r.i(), new Painter.Surface(m)); return new Data.Writer().i(m.getWidth()).i(m.getHeight()).done(); }
            default: throw new IllegalArgumentException("op " + op);
        }
    }
    private Sys sys; public boolean onPermissions(int code) { return sys != null && sys.onPermissions(code); }
    Activity activity() { for (Context c = getContext(); c instanceof ContextWrapper; c = ((ContextWrapper) c).getBaseContext()) if (c instanceof Activity) return (Activity) c; return null; }

    // ---- menú: aparece en la barra de la app
    static final class Item { String id, title; boolean separator, enabled, checked; final List<Item> items = new ArrayList<>(); }
    final List<Item> menu = new ArrayList<>(); Runnable menuChanged;
    private static void readMenu(Data.Reader r, List<Item> o) { int n = r.i(); for (int i = 0; i < n; i++) { Item m = new Item(); m.id = r.s(); m.title = r.s(); m.separator = r.z(); m.enabled = r.z(); m.checked = r.z(); readMenu(r, m.items); o.add(m); } }
    void fillMenu(android.view.Menu m, List<Item> l) { for (Item i : l) { if (i.separator) continue; if (!i.items.isEmpty()) { fillMenu(m.addSubMenu(i.title), i.items); continue; } m.add(i.title).setEnabled(i.enabled).setCheckable(i.checked).setChecked(i.checked).setOnMenuItemClickListener(x -> { if (eng != 0) nativeMenu(eng, i.id); return true; }); } }

    // ---- alert, confirm y prompt son síncronos en la web: se atiende un bucle anidado hasta la respuesta
    private static final class Done extends RuntimeException { Done() { super(null, null, false, false); } }
    private byte[] alert(String kind, String msg, String def) {
        int[] ok = {0}; String[] out = {def}; EditText f = kind.equals("prompt") ? new EditText(getContext()) : null; MaterialAlertDialogBuilder b = new MaterialAlertDialogBuilder(getContext()).setMessage(msg).setPositiveButton(android.R.string.ok, (d, w) -> { ok[0] = 1; if (f != null) out[0] = f.getText().toString(); }); if (!kind.equals("alert")) b.setNegativeButton(android.R.string.cancel, null); if (f != null) { f.setText(def); b.setView(f); }
        b.setOnDismissListener(d -> ui.post(() -> { throw new Done(); })); b.show(); try { Looper.loop(); } catch (Done e) { /* respuesta recibida */ } return new Data.Writer().i(ok[0]).s(out[0]).done();
    }

    /** Android no tiene un selector de color: este usa un cuadro de diálogo y tres Slider de Material. */
    private void pickColor(String hex) {
        Context c = getContext(); int[] v = {0}; try { v[0] = Integer.parseInt(hex.replace("#", ""), 16); } catch (NumberFormatException e) { /* color no válido: negro */ } android.widget.LinearLayout l = new android.widget.LinearLayout(c); l.setOrientation(android.widget.LinearLayout.VERTICAL); int p = st.px(24); l.setPadding(p, st.px(16), p, 0); View swatch = new View(c); swatch.setBackgroundColor(0xFF000000 | v[0]); l.addView(swatch, new android.widget.LinearLayout.LayoutParams(-1, st.px(56))); String[] names = {"Rojo", "Verde", "Azul"};
        for (int i = 0; i < 3; i++) { int sh = 16 - 8 * i; android.widget.TextView t = new androidx.appcompat.widget.AppCompatTextView(c); t.setText(names[i]); t.setPadding(0, st.px(12), 0, 0); l.addView(t); com.google.android.material.slider.Slider s = new com.google.android.material.slider.Slider(c); s.setValueFrom(0); s.setValueTo(255); s.setStepSize(1); s.setValue(v[0] >> sh & 255); s.setContentDescription(names[i]); s.addOnChangeListener((q, x, user) -> { v[0] = v[0] & ~(255 << sh) | (int) x << sh; swatch.setBackgroundColor(0xFF000000 | v[0]); color(v[0], false); }); l.addView(s); }
        int first = v[0]; boolean[] ok = {false}; new MaterialAlertDialogBuilder(c).setView(l).setPositiveButton(android.R.string.ok, (d, w) -> ok[0] = true).setNegativeButton(android.R.string.cancel, null).setOnDismissListener(d -> color(ok[0] ? v[0] : first, true)).show();
    }
    private void color(int v, boolean done) { if (eng != 0) nativeColor(eng, String.format("#%06x", v & 0xFFFFFF), done); }

    // ---- archivos: el selector entrega un URI; el motor trabaja con una copia local
    private void dialog(int token, Data.Reader r) {
        Activity a = activity(); int kind = r.i(); r.s(); String name = r.s(); String[] ext = r.ss(); boolean multi = r.z(); if (a == null || kind == 2) { if (eng != 0) nativeDialog(eng, token, new String[0]); if (kind == 2) Log.w("w2n", "elegir carpetas no está disponible en Android"); return; } req = token; saveName = kind == 1 ? (name.isEmpty() ? "archivo" : name) : null; String[] mime = new String[ext.length]; for (int i = 0; i < ext.length; i++) { String m = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext[i]); mime[i] = m == null ? "application/octet-stream" : m; }
        Intent i = new Intent(kind == 1 ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(mime.length == 1 ? mime[0] : "*/*"); if (mime.length > 1) i.putExtra(Intent.EXTRA_MIME_TYPES, mime); if (kind == 1) i.putExtra(Intent.EXTRA_TITLE, saveName); else i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multi); a.startActivityForResult(i, 7201);
    }
    /** La Activity reenvía aquí el resultado del selector de archivos. */
    public boolean onFileResult(int code, int result, Intent d) {
        if (sys != null && sys.onResult(code, result, d)) return true; if (code != 7201 || eng == 0) return false; List<String> p = new ArrayList<>(); if (result == Activity.RESULT_OK && d != null) { List<Uri> u = new ArrayList<>(); if (d.getClipData() != null) for (int i = 0; i < d.getClipData().getItemCount(); i++) u.add(d.getClipData().getItemAt(i).getUri()); else if (d.getData() != null) u.add(d.getData()); for (Uri x : u) try { p.add(saveName != null ? saveTo(x) : copy(x)); } catch (IOException e) { Log.e("w2n", "no se pudo leer " + x, e); } } nativeDialog(eng, req, p.toArray(new String[0])); return true;
    }
    private File box(String n) throws IOException { File d = new File(getContext().getCacheDir(), "w2n/" + System.nanoTime()); if (!d.mkdirs()) throw new IOException("no se pudo crear la carpeta temporal"); return new File(d, new File(n).getName()); }  // getName evita rutas en el nombre
    private static void pipe(InputStream i, OutputStream o) throws IOException { byte[] b = new byte[65536]; int n; while ((n = i.read(b)) > 0) o.write(b, 0, n); }
    private String copy(Uri u) throws IOException { String n = "archivo"; try (Cursor c = getContext().getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (c != null && c.moveToFirst() && c.getString(0) != null) n = c.getString(0); } File f = box(n); try (InputStream i = getContext().getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(f)) { if (i == null) throw new IOException("vacío"); pipe(i, o); } return f.getAbsolutePath(); }
    /** Entrega una ruta local y, cada vez que la app la escribe, copia el contenido al documento elegido. */
    @SuppressWarnings("deprecation") private String saveTo(Uri u) throws IOException { File f = box(saveName); FileObserver w = new FileObserver(f.getParent(), FileObserver.CLOSE_WRITE) { @Override public void onEvent(int e, String p) { try (InputStream i = new FileInputStream(f); OutputStream o = getContext().getContentResolver().openOutputStream(u, "wt")) { if (o != null) pipe(i, o); } catch (IOException x) { Log.e("w2n", "no se pudo guardar", x); } } }; w.startWatching(); watch.add(w); return f.getAbsolutePath(); }

    private void notifyUser(String t, String s) {
        Context c = getContext(); Activity a = activity(); if (Build.VERSION.SDK_INT >= 33 && c.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) { if (a != null) a.requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 7202); Log.w("w2n", "falta el permiso de notificaciones: se pidió ahora"); return; }
        NotificationManager m = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE); m.createNotificationChannel(new NotificationChannel("w2n", "Avisos", NotificationManager.IMPORTANCE_DEFAULT)); m.notify((int) System.nanoTime(), new NotificationCompat.Builder(c, "w2n").setSmallIcon(android.R.drawable.ic_dialog_info).setContentTitle(t).setContentText(s).setAutoCancel(true).build());
    }

    private native long nativeCreate(byte[] pack, String dir, String page); private native void nativeDestroy(long e); private native void nativeFrame(long e); private native void nativeTimer(long e, int id); private native void nativeWake(long e); private native void nativeResize(long e); private native boolean nativePointer(long e, String t, int v, float x, float y, float wx, float wy, int button, int id, int kind, int buttons, int mods, float pressure, int clicks); private native boolean nativeWheel(long e, int v, float x, float y, float wx, float wy, float dx, float dy, int mods); private native int nativeTouchMode(long e, int v); private native void nativeColor(long e, String c, boolean done); private native void nativeVisibility(long e, boolean on); private native void nativeSurface(long e, int v, Surface s); private native void nativeEdit(long e, int v, int at, int removed, String t); private native void nativeSelect(long e, int v, int a, int b); private native void nativeAction(long e, int v, int a, String s, double n); private native boolean nativeKey(long e, String t, String k, int m); private native void nativeDialog(long e, int t, String[] p); private native void nativeMenu(long e, String id); private native boolean nativeBack(long e); private native String nativeEval(long e, String js); private native int nativeViewId(long e, String id);
}
