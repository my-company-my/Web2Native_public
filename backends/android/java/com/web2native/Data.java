package com.web2native;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/** Datos que cruzan JNI: formato little endian, igual que las clases W y R de jni_backend.cpp. */
final class Data {
    static final class Reader {
        private final ByteBuffer b;
        Reader(byte[] d) { b = ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN); }
        int i() { return b.getInt(); }
        float f() { return b.getFloat(); }
        boolean z() { return b.get() != 0; }
        String s() { byte[] r = new byte[i()]; b.get(r); return new String(r, StandardCharsets.UTF_8); }
        String[] ss() { String[] r = new String[i()]; for (int k = 0; k < r.length; k++) r[k] = s(); return r; }
        byte[] rest() { byte[] r = new byte[b.remaining()]; b.get(r); return r; }
        /** Color: código de color del sistema (0 si no hay) y ARGB. */
        Paint2 c() { Paint2 p = new Paint2(); p.sys = i(); p.argb = i(); return p; }
    }
    static final class Writer {
        private final ByteArrayOutputStream o = new ByteArrayOutputStream();
        Writer i(int v) { o.write(v); o.write(v >> 8); o.write(v >> 16); o.write(v >> 24); return this; }
        Writer f(float v) { return i(Float.floatToRawIntBits(v)); }
        Writer s(String v) { byte[] b = v.getBytes(StandardCharsets.UTF_8); i(b.length); o.write(b, 0, b.length); return this; }
        byte[] done() { return o.toByteArray(); }
    }
    static final class Paint2 { int sys, argb; boolean empty() { return sys == 0 && (argb >>> 24) == 0; } boolean same(Paint2 p) { return sys == p.sys && argb == p.argb; } }

    static Shadow[] shadows(Reader r) { Shadow[] l = new Shadow[r.i()]; for (int k = 0; k < l.length; k++) { Shadow h = l[k] = new Shadow(); h.x = r.f(); h.y = r.f(); h.blur = r.f(); h.spread = r.f(); h.color = r.c(); h.inset = r.z(); } return l; }
    /** Etapa de filter: matriz de color, desenfoque o sombra. */
    static final class Stage { float[] m; float blur; Shadow drop; }
    static Stage[] stages(Reader r) { Stage[] l = new Stage[r.i()]; for (int k = 0; k < l.length; k++) { Stage s = l[k] = new Stage(); int t = r.i(); if (t == 0) { s.m = new float[20]; for (int q = 0; q < 20; q++) s.m[q] = r.f(); } else if (t == 1) s.blur = r.f(); else s.drop = shadows(r)[0]; } return l; }
    static final class Run { String text; String[] family; float size, spacing, rise; int weight, deco, attachment; boolean italic; Paint2 color, background; Shadow[] shadow; }
    static final class Text {
        int align; float lineHeight; boolean wrap, ellipsis, breakAny, selectable, editable; String hint; Paint2 hintColor; float indent; Paint2 sel; float[][] att, paras; Run[] runs;
        static Text read(Reader r) {
            Text t = new Text(); t.align = r.i(); t.lineHeight = r.f(); t.wrap = r.z(); t.ellipsis = r.z(); t.breakAny = r.z(); t.selectable = r.z(); t.editable = r.z(); t.hint = r.s(); t.hintColor = r.c(); t.indent = r.f(); t.sel = r.c(); t.paras = new float[r.i()][]; for (int k = 0; k < t.paras.length; k++) t.paras[k] = new float[]{r.f(), r.f(), r.f(), r.f(), r.i()}; t.att = new float[r.i()][]; for (int k = 0; k < t.att.length; k++) t.att[k] = new float[]{r.f(), r.f(), r.f()}; t.runs = new Run[r.i()];
            for (int k = 0; k < t.runs.length; k++) { Run q = t.runs[k] = new Run(); q.text = r.s(); q.family = r.ss(); q.size = r.f(); q.weight = r.i(); q.italic = r.z(); q.color = r.c(); q.background = r.c(); q.deco = r.i(); q.spacing = r.f(); q.rise = r.f(); q.attachment = r.i(); q.shadow = shadows(r); }
            return t;
        }
    }
    static final class Control {
        int kind, selected, rows, cols, weight, align; String text, placeholder, type; boolean enabled, checked, natural, readOnly, primary, indeterminate, italic, dark; String[] options, family; boolean[] off; float value, min, max, step, fontSize, lineHeight; Paint2 color, hint, tint;
        static Control read(Reader r) {
            Control c = new Control(); c.kind = r.i(); c.text = r.s(); c.placeholder = r.s(); c.type = r.s(); c.enabled = r.z(); c.checked = r.z(); c.natural = r.z(); c.readOnly = r.z(); c.primary = r.z(); c.options = r.ss(); c.off = new boolean[c.options.length]; for (int k = 0; k < c.off.length; k++) c.off[k] = r.z(); c.selected = r.i(); c.value = r.f(); c.min = r.f(); c.max = r.f(); c.step = r.f(); c.indeterminate = r.z(); c.rows = r.i(); c.cols = r.i(); c.family = r.ss(); c.fontSize = r.f(); c.weight = r.i(); c.italic = r.z(); c.color = r.c(); c.hint = r.c(); c.tint = r.c(); c.align = r.i(); c.dark = r.z(); c.lineHeight = r.f(); return c;
        }
    }
    static final class Gradient { float angle; boolean radial; Paint2[] colors; float[] pos; }
    static final class Shadow { float x, y, blur, spread; Paint2 color; boolean inset; }
    static final class Style {
        Paint2 background = new Paint2(); Gradient[] gradient = {}; float[] border = new float[4], radius = new float[4]; int[] borderStyle = new int[4]; Paint2[] borderColor = {new Paint2(), new Paint2(), new Paint2(), new Paint2()}; Shadow[] shadow = {}; float opacity = 1; float[] m = {1, 0, 0, 1, 0, 0}; boolean clip, visible = true, hit = true, scrollX, scrollY, pixelated; int fit; float[] poly = {}; String label = "", role = ""; Stage[] filter = {}, backdrop = {}; int blend; boolean isolate;
        static Style read(Reader r) {
            Style s = new Style(); s.background = r.c(); s.gradient = new Gradient[r.i()]; for (int k = 0; k < s.gradient.length; k++) { Gradient g = s.gradient[k] = new Gradient(); g.angle = r.f(); g.radial = r.z(); int n = r.i(); g.colors = new Paint2[n]; g.pos = new float[n]; for (int q = 0; q < n; q++) { g.colors[q] = r.c(); g.pos[q] = r.f(); } }
            for (int k = 0; k < 4; k++) { s.border[k] = r.f(); s.borderStyle[k] = r.i(); s.borderColor[k] = r.c(); s.radius[k] = r.f(); } s.shadow = shadows(r);
            s.opacity = r.f(); for (int k = 0; k < 6; k++) s.m[k] = r.f(); s.clip = r.z(); s.visible = r.z(); s.hit = r.z(); s.fit = r.i(); s.scrollX = r.z(); s.scrollY = r.z(); s.pixelated = r.z(); s.poly = new float[r.i()]; for (int k = 0; k < s.poly.length; k++) s.poly[k] = r.f(); s.label = r.s(); s.role = r.s(); s.filter = stages(r); s.backdrop = stages(r); s.blend = r.i(); s.isolate = r.z(); return s;
        }
    }
    static final class Table { String[] header; String[][] rows; static Table read(Reader r) { Table t = new Table(); t.header = r.ss(); t.rows = new String[r.i()][]; for (int k = 0; k < t.rows.length; k++) t.rows[k] = r.ss(); return t; } int cols() { int n = header.length; for (String[] q : rows) n = Math.max(n, q.length); return n; } }
    private Data() {}
}
