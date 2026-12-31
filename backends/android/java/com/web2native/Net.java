package com.web2native;

import android.util.Base64;
import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.CookieHandler;
import java.net.CookieManager;
import java.net.CookiePolicy;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.Proxy;
import java.net.ProxySelector;
import java.net.Socket;
import java.net.URI;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import org.json.JSONArray;
import org.json.JSONObject;

/** Red: HttpURLConnection para HTTP y un cliente RFC 6455 sobre Socket para WebSocket (Android no trae uno). */
final class Net {
    static final CookieManager jar = new CookieManager(null, CookiePolicy.ACCEPT_ORIGINAL_SERVER);
    static final class Fetch extends Sys.Session {
        private volatile HttpURLConnection h;
        @Override void open(JSONObject a, byte[] body) { sys.io.execute(() -> run(a, body)); }
        private void run(JSONObject a, byte[] body) {
            try {
                URL u = new URL(a.getString("url")); HttpURLConnection c = h = (HttpURLConnection) u.openConnection(); if (closed) return; c.setInstanceFollowRedirects(false); c.setConnectTimeout(60000); String m = a.getString("method"); boolean cookies = a.optBoolean("cookies", true); try { c.setRequestMethod(m); } catch (java.net.ProtocolException e) { force(c, m); } String cache = a.optString("cache"); if (cache.equals("no-store") || cache.equals("reload") || cache.equals("no-cache")) { c.setUseCaches(false); c.setRequestProperty("Cache-Control", "no-cache"); }
                JSONArray hs = a.getJSONArray("headers"); boolean enc = false; for (int i = 0; i < hs.length(); i++) { String k = hs.getJSONArray(i).getString(0); if (k.equalsIgnoreCase("host") || k.equalsIgnoreCase("content-length") || k.equalsIgnoreCase("connection")) continue; enc |= k.equalsIgnoreCase("accept-encoding"); c.addRequestProperty(k, hs.getJSONArray(i).getString(1)); }
                if (cookies) for (Map.Entry<String, List<String>> e : jar.get(u.toURI(), new java.util.HashMap<>()).entrySet()) if (!e.getValue().isEmpty() && c.getRequestProperty(e.getKey()) == null) c.setRequestProperty(e.getKey(), String.join("; ", e.getValue()));
                if (c.getRequestProperty("Content-Type") == null && (body != null || m.equals("POST") || m.equals("PUT") || m.equals("PATCH"))) c.setRequestProperty("Content-Type", "application/octet-stream"); if (body != null) { c.setDoOutput(true); c.setFixedLengthStreamingMode(body.length); try (OutputStream o = c.getOutputStream()) { o.write(body); } } else if (m.equals("POST") || m.equals("PUT") || m.equals("PATCH")) { c.setDoOutput(true); c.setFixedLengthStreamingMode(0); c.getOutputStream().close(); }
                int st = c.getResponseCode(); if (st < 0) throw new IOException("respuesta HTTP no válida"); if (cookies) jar.put(u.toURI(), c.getHeaderFields()); JSONArray r = new JSONArray(); for (Map.Entry<String, List<String>> e : c.getHeaderFields().entrySet()) if (e.getKey() != null && !e.getKey().toLowerCase(Locale.ROOT).startsWith("x-android-")) for (String v : e.getValue()) r.put(new JSONArray().put(e.getKey()).put(v)); String msg = c.getResponseMessage(); reply("head", Sys.obj("status", st, "statusText", msg == null ? "" : msg, "headers", r));
                InputStream in = st >= 400 ? c.getErrorStream() : m.equals("HEAD") || st == 204 || st == 304 ? null : c.getInputStream(); if (in != null && "gzip".equalsIgnoreCase(c.getHeaderField("Content-Encoding"))) in = new java.util.zip.GZIPInputStream(in); if (in != null) try (InputStream i = in) { byte[] b = new byte[65536]; int n; while (!closed && (n = i.read(b)) >= 0) if (n > 0) reply("data", null, java.util.Arrays.copyOf(b, n)); } reply("end");
            } catch (Exception e) { fail("NetworkError", e.getClass().getSimpleName() + (e.getMessage() == null ? "" : ": " + e.getMessage())); }
        }
        /** HttpURLConnection rechaza métodos como PATCH en algunas versiones: se fija el campo. */
        private static void force(HttpURLConnection c, String m) throws IOException { try { Object t = c; try { java.lang.reflect.Field d = c.getClass().getDeclaredField("delegate"); d.setAccessible(true); t = d.get(c); } catch (NoSuchFieldException e) { /* conexión directa */ } java.lang.reflect.Field f = HttpURLConnection.class.getDeclaredField("method"); f.setAccessible(true); f.set(t, m); if (t != c) f.set(c, m); } catch (ReflectiveOperationException e) { throw new IOException("el sistema no admite el método " + m, e); } }
        @Override void close() { HttpURLConnection c = h; if (c != null) sys.io.execute(c::disconnect); }
    }

    static final class Ws extends Sys.Session {
        private volatile Socket s; private OutputStream out; private final ExecutorService tx = Executors.newSingleThreadExecutor(r -> { Thread t = new Thread(r, "w2n-ws"); t.setDaemon(true); return t; }); private static final SecureRandom RND = new SecureRandom(); private boolean sentClose; private static final int MAX = 256 << 20;
        @Override void open(JSONObject a, byte[] d) { new Thread(() -> run(a), "w2n-ws-rx").start(); }
        private void run(JSONObject a) {
            try {
                URI u = new URI(a.getString("url")); boolean tls = u.getScheme().equals("wss"); int port = u.getPort() < 0 ? tls ? 443 : 80 : u.getPort(); String host = u.getHost(), bare = host.startsWith("[") ? host.substring(1, host.length() - 1) : host; Socket k = tunnel(tls, host, bare, port); if (tls) { SSLSocket q = (SSLSocket) ((SSLSocketFactory) SSLSocketFactory.getDefault()).createSocket(k, bare, port, true); SSLParameters p = q.getSSLParameters(); p.setEndpointIdentificationAlgorithm("HTTPS"); q.setSSLParameters(p); q.startHandshake(); if (!HttpsURLConnection.getDefaultHostnameVerifier().verify(bare, q.getSession())) throw new IOException("el certificado no corresponde a " + bare); k = q; } s = k; if (closed) { k.close(); return; } k.setTcpNoDelay(true); k.setSoTimeout(0);
                byte[] n = new byte[16]; RND.nextBytes(n); String key = Base64.encodeToString(n, Base64.NO_WRAP), path = (u.getRawPath() == null || u.getRawPath().isEmpty() ? "/" : u.getRawPath()) + (u.getRawQuery() == null ? "" : "?" + u.getRawQuery()); StringBuilder q = new StringBuilder("GET " + path + " HTTP/1.1\r\nHost: " + host + (u.getPort() < 0 || port == (tls ? 443 : 80) ? "" : ":" + port) + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\nOrigin: w2n://app\r\n"); JSONArray pr = a.optJSONArray("protocols"); if (pr != null && pr.length() > 0) q.append("Sec-WebSocket-Protocol: ").append(pr.join(", ").replace("\"", "")).append("\r\n"); URI hu = new URI((tls ? "https" : "http") + u.toString().substring(tls ? 3 : 2)); List<String> ck = jar.get(hu, new java.util.HashMap<>()).get("Cookie"); if (ck != null && !ck.isEmpty()) q.append("Cookie: ").append(String.join("; ", ck)).append("\r\n"); if (u.getRawUserInfo() != null) q.append("Authorization: Basic ").append(Base64.encodeToString(u.getUserInfo().getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP)).append("\r\n");
                out = new BufferedOutputStream(k.getOutputStream(), 65536); out.write(q.append("\r\n").toString().getBytes(StandardCharsets.ISO_8859_1)); out.flush(); InputStream in = new BufferedInputStream(k.getInputStream(), 65536); String st = line(in); if (!st.matches("HTTP/1\\.1 101.*")) throw new IOException("el servidor respondió: " + st); String acc = "", proto = "", l; boolean up = false; while (!(l = line(in)).isEmpty()) { int c = l.indexOf(':'); if (c < 0) continue; String h = l.substring(0, c).trim().toLowerCase(Locale.ROOT), v = l.substring(c + 1).trim(); if (h.equals("sec-websocket-accept")) acc = v; else if (h.equals("sec-websocket-protocol")) proto = v; else if (h.equals("upgrade")) up = v.equalsIgnoreCase("websocket"); else if (h.equals("sec-websocket-extensions")) throw new IOException("el servidor activó una extensión que no se pidió"); }
                if (!up || !acc.equals(Base64.encodeToString(MessageDigest.getInstance("SHA-1").digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.US_ASCII)), Base64.NO_WRAP))) throw new IOException("saludo de WebSocket no válido"); if (!proto.isEmpty() && (pr == null || !pr.toString().contains("\"" + proto + "\""))) throw new IOException("el servidor eligió un subprotocolo que no se pidió"); reply("open", Sys.obj("protocol", proto)); loop(in);
            } catch (Exception e) { if (sentClose) reply("end", Sys.obj("code", 1006, "clean", false)); else fail("NetworkError", e.getMessage() == null ? e.toString() : e.getMessage()); } finally { stop(); }
        }
        private Socket tunnel(boolean tls, String host, String bare, int port) throws Exception {
            for (Proxy p : ProxySelector.getDefault() == null ? java.util.Collections.<Proxy>emptyList() : ProxySelector.getDefault().select(new URI((tls ? "https" : "http") + "://" + host + ":" + port + "/"))) if (p.type() == Proxy.Type.HTTP) { InetSocketAddress x = (InetSocketAddress) p.address(); Socket k = new Socket(); k.connect(new InetSocketAddress(x.getHostString(), x.getPort()), 60000); k.getOutputStream().write(("CONNECT " + host + ":" + port + " HTTP/1.1\r\nHost: " + host + ":" + port + "\r\n\r\n").getBytes(StandardCharsets.ISO_8859_1)); InputStream i = k.getInputStream(); String r = line(i); if (!r.matches("HTTP/1\\.[01] 200.*")) { k.close(); throw new IOException("el proxy respondió: " + r); } while (!line(i).isEmpty()) { } return k; }
            Socket k = new Socket(); k.connect(new InetSocketAddress(bare, port), 60000); return k;
        }
        private static String line(InputStream i) throws IOException { ByteArrayOutputStream b = new ByteArrayOutputStream(); int c; while ((c = i.read()) != '\n') { if (c < 0) throw new EOFException("conexión cerrada"); if (c != '\r') b.write(c); if (b.size() > 65536) throw new IOException("cabecera demasiado larga"); } return b.toString("ISO-8859-1"); }
        private static byte[] exact(InputStream i, int n) throws IOException { byte[] b = new byte[Math.min(n, 65536)]; int at = 0; while (at < n) { if (at == b.length) b = java.util.Arrays.copyOf(b, Math.min(n, b.length * 2)); int r = i.read(b, at, b.length - at); if (r < 0) throw new EOFException("conexión cerrada"); at += r; } return b; }
        private void loop(InputStream in) throws IOException {
            ByteArrayOutputStream msg = null; int type = 0;
            for (;;) {
                byte[] h = exact(in, 2); int op = h[0] & 15; boolean fin = (h[0] & 0x80) != 0; long n = h[1] & 0x7F; if ((h[0] & 0x70) != 0 || (h[1] & 0x80) != 0) { die(1002); return; } if (n == 126) { byte[] x = exact(in, 2); n = (x[0] & 255) << 8 | x[1] & 255; } else if (n == 127) { byte[] x = exact(in, 8); n = 0; for (byte y : x) n = n << 8 | y & 255; } if (n < 0 || n > MAX || msg != null && msg.size() + n > MAX) { die(1009); return; } if (op >= 8 && (!fin || n > 125)) { die(1002); return; } byte[] p = exact(in, (int) n);
                switch (op) {
                    case 0: case 1: case 2: if (op != 0 == (msg != null)) { die(1002); return; } if (op != 0) { type = op; if (fin) { if (!deliver(op, p)) return; break; } msg = new ByteArrayOutputStream(); } msg.write(p, 0, p.length); if (fin) { byte[] all = msg.toByteArray(); msg = null; if (!deliver(type, all)) return; } break;
                    case 8: { int code = p.length >= 2 ? (p[0] & 255) << 8 | p[1] & 255 : 1005; String why = p.length > 2 ? new String(p, 2, p.length - 2, StandardCharsets.UTF_8) : ""; if (!sentClose) { byte[] e = p.length >= 2 ? java.util.Arrays.copyOf(p, 2) : new byte[0]; try { tx.submit(() -> { frame(8, e); return null; }).get(); } catch (Exception x) { /* el otro lado ya cerró */ } } reply("end", Sys.obj("code", code, "reason", why, "clean", true)); return; }
                    case 9: send(10, p); break; case 10: break; default: die(1002); return;
                }
            }
        }
        private boolean deliver(int t, byte[] b) { if (t == 1) try { StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(b)); } catch (java.nio.charset.CharacterCodingException e) { die(1007); return false; } reply(t == 1 ? "text" : "bin", null, b); return true; }
        private void die(int code) { send(8, new byte[]{(byte) (code >> 8), (byte) code}); reply("end", Sys.obj("code", 1006, "clean", false)); }
        private void frame(int op, byte[] p) throws IOException { byte[] m = new byte[4]; RND.nextBytes(m); int n = p.length; out.write(0x80 | op); if (n < 126) out.write(0x80 | n); else if (n < 65536) { out.write(0xFE); out.write(n >> 8); out.write(n); } else { out.write(0xFF); for (int i = 56; i >= 0; i -= 8) out.write((int) ((long) n >> i)); } out.write(m); byte[] x = new byte[n]; for (int i = 0; i < n; i++) x[i] = (byte) (p[i] ^ m[i & 3]); out.write(x); out.flush(); }
        private void send(int op, byte[] p) { if (!tx.isShutdown()) tx.execute(() -> { try { frame(op, p); if (op == 1 || op == 2) reply("sent", Sys.obj("n", p.length)); } catch (IOException e) { stop(); } }); }
        @Override void command(String c, JSONObject a, byte[] d) { byte[] b = d == null ? new byte[0] : d; if (c.equals("send")) send(a.optBoolean("text") ? 1 : 2, b); else if (c.equals("shut")) { if (out == null) { reply("end", Sys.obj("code", 1006, "clean", false)); stop(); return; } sentClose = true; byte[] r = a.optString("reason").getBytes(StandardCharsets.UTF_8), x = new byte[2 + r.length]; int k = a.optInt("code", 1000); x[0] = (byte) (k >> 8); x[1] = (byte) k; System.arraycopy(r, 0, x, 2, r.length); send(8, x); sys.ui.postDelayed(() -> { if (!closed) { reply("end", Sys.obj("code", 1006, "clean", false)); stop(); } }, 5000); } }
        private synchronized void stop() { if (tx.isShutdown()) return; Socket k = s; tx.execute(() -> { try { if (k != null) k.close(); } catch (IOException e) { /* ya cerrado */ } }); tx.shutdown(); } @Override void close() { stop(); }
    }
}
