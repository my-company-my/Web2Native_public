package com.web2native;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.graphics.BitmapFactory;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.speech.RecognitionListener;
import android.speech.RecognizerIntent;
import android.speech.SpeechRecognizer;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.speech.tts.Voice;
import android.view.WindowManager;
import android.widget.ArrayAdapter;
import android.widget.ListView;
import androidx.appcompat.app.AlertDialog;
import androidx.core.content.ContextCompat;
import androidx.core.content.FileProvider;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Servicios del sistema (protocolo en core/system.h). Cada sesión abierta por JS es un objeto Session. */
final class Sys {
    /** Sesión abierta. Las órdenes llegan en el hilo principal; reply() se puede llamar desde cualquiera. */
    abstract static class Session {
        int id; Sys sys; volatile boolean closed;
        abstract void open(JSONObject a, byte[] d) throws Exception; void command(String c, JSONObject a, byte[] d) throws Exception { } void close() { }
        void reply(String ev, JSONObject j, byte[] d) { if (!closed) { if (ev.equals("ok") || ev.equals("error") || ev.equals("end")) end(); nativeSys(id, ev, j == null ? "{}" : j.toString(), d); } } void reply(String ev) { reply(ev, null, null); } void reply(String ev, JSONObject j) { reply(ev, j, null); }
        void fail(String name, String msg) { reply("error", obj("name", name, "message", msg == null ? name : msg)); } void done(JSONObject a, JSONObject r, byte[] d) { if (r == null) r = new JSONObject(); put(r, "q", a.optInt("q")); reply("done", r, d); } void done(JSONObject a) { done(a, null, null); } void bad(JSONObject a, String name, String msg) { reply("fail", obj("q", a.optInt("q"), "name", name, "message", msg == null ? name : msg)); }
        private void end() { closed = true; sys.ui.post(() -> { if (sys.all.remove(id) != null) close(); }); }
    }
    static native void nativeSys(int id, String ev, String json, byte[] data);
    static JSONObject obj(Object... kv) { JSONObject o = new JSONObject(); for (int i = 0; i < kv.length; i += 2) put(o, (String) kv[i], kv[i + 1]); return o; }
    static void put(JSONObject o, String k, Object v) { try { o.put(k, v == null ? JSONObject.NULL : v instanceof Float ? (Object) ((Float) v).doubleValue() : v); } catch (JSONException e) { throw new IllegalArgumentException(k, e); } }

    final W2NHost host; final Context c; final Handler ui = new Handler(Looper.getMainLooper()); final HashMap<Integer, Session> all = new HashMap<>(); final ExecutorService io = Executors.newCachedThreadPool(r -> { Thread t = new Thread(r, "w2n-sys"); t.setDaemon(true); return t; }); final Devices.Pads pads = new Devices.Pads();
    Sys(W2NHost h) { host = h; c = h.getContext(); }

    boolean run(int id, String op, String json, byte[] d) {
        if (op.equals(".closeAll")) { for (Session s : new ArrayList<>(all.values())) shut(s); all.clear(); return true; }
        if (op.startsWith(".")) { Session s = all.get(id); if (s == null) return true; if (op.equals(".close")) { all.remove(id); shut(s); return true; } try { s.command(op.substring(1), new JSONObject(json), d); } catch (Exception e) { JSONObject a; try { a = new JSONObject(json); } catch (JSONException x) { a = new JSONObject(); } if (a.has("q")) s.bad(a, name(e), e.getMessage()); else s.fail(name(e), e.getMessage()); } return true; }
        Session s = make(op); if (s == null) return false; s.id = id; s.sys = this; all.put(id, s); try { s.open(new JSONObject(json), d); } catch (Exception e) { s.fail(name(e), e.getMessage()); } return true;
    }
    static void shut(Session s) { s.closed = true; try { s.close(); } catch (RuntimeException e) { android.util.Log.w("w2n", "al cerrar: " + e); } }
    static String name(Exception e) { return e instanceof SecurityException ? "NotAllowedError" : e instanceof IOException ? "NetworkError" : "OperationError"; }
    private Session make(String op) {
        switch (op) {
            case "net.fetch": return new Net.Fetch(); case "net.ws": return new Net.Ws();
            case "midi.open": return new Devices.Midi(); case "pad.open": return pads.session(); case "bt.available": return new Devices.BtState(); case "bt.scan": return new Devices.BtScan(); case "bt.open": return new Devices.Bt(); case "usb.list": case "serial.list": case "hid.list": return new Devices.UsbList(op); case "usb.open": return new Devices.Usb(); case "serial.open": return new Devices.Serial(); case "hid.open": return new Devices.Hid();
            case "media.list": return new Media.Devs(); case "media.open": return new Media.Capture(); case "rec.open": return new Media.Recorder(); case "player.open": return new Media.Player();
            case "pick.open": return new Pick(); case "notify.permission": case "notify.ask": return new NotifyPerm(op.endsWith("ask")); case "notify.show": return new Notify(); case "share": return new Share(); case "geo.open": return new Geo(); case "wake.open": return new Wake(); case "session.open": return new MSession(); case "tts.voices": return new Voices(); case "tts.speak": return new Speak(); case "stt.open": return new Stt(); case "perm.query": return new Query(); case "vibrate": return new Vibrate(); default: return null;
        }
    }

    // ---- permisos en tiempo de ejecución
    private final HashMap<Integer, Object[]> asks = new HashMap<>(); private int nextAsk = 7300;
    interface Granted { void run(boolean ok) throws Exception; }
    boolean has(String p) { return c.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED; }
    void need(Session s, Granted f, String... p) {
        List<String> miss = new ArrayList<>(); for (String x : p) if (!has(x)) miss.add(x); Runnable go = () -> { boolean ok = true; for (String x : p) ok &= has(x); if (s.closed) return; try { f.run(ok); } catch (Exception e) { s.fail(name(e), e.getMessage()); } }; Activity a = host.activity(); if (miss.isEmpty() || a == null) { go.run(); return; } int code = nextAsk++; asks.put(code, new Object[]{go}); a.requestPermissions(miss.toArray(new String[0]), code);
    }
    boolean onPermissions(int code) { Object[] o = asks.remove(code); if (o == null) return false; ((Runnable) o[0]).run(); return true; }
    interface Result { void run(int code, Intent d); } private final HashMap<Integer, Result> results = new HashMap<>();
    void start(Intent i, Result r) { Activity a = host.activity(); if (a == null) { r.run(Activity.RESULT_CANCELED, null); return; } int code = nextAsk++; results.put(code, r); a.startActivityForResult(i, code); }
    boolean onResult(int code, int res, Intent d) { Result r = results.remove(code); if (r == null) return false; r.run(res, d); return true; }
    static final class Query extends Session { @Override void open(JSONObject a, byte[] d) { String n = a.optString("name"), p = n.equals("microphone") ? Manifest.permission.RECORD_AUDIO : n.equals("camera") ? Manifest.permission.CAMERA : n.equals("geolocation") ? Manifest.permission.ACCESS_COARSE_LOCATION : n.equals("notifications") ? Build.VERSION.SDK_INT >= 33 ? Manifest.permission.POST_NOTIFICATIONS : null : n.equals("bluetooth") ? Build.VERSION.SDK_INT >= 31 ? Manifest.permission.BLUETOOTH_CONNECT : Manifest.permission.ACCESS_FINE_LOCATION : null; reply("ok", obj("state", p == null || sys.has(p) ? "granted" : "prompt")); } }

    // ---- selector de dispositivos: un diálogo de Material con la lista viva
    static final class Pick extends Session {
        private ArrayAdapter<String> ad; private final List<String> ids = new ArrayList<>(); private AlertDialog dlg; private boolean picked;
        @Override void open(JSONObject a, byte[] d) { ad = new ArrayAdapter<>(sys.host.getContext(), android.R.layout.simple_list_item_1); ListView l = new ListView(sys.host.getContext()); l.setAdapter(ad); android.widget.FrameLayout f = new android.widget.FrameLayout(sys.host.getContext()); com.google.android.material.progressindicator.LinearProgressIndicator bar = new com.google.android.material.progressindicator.LinearProgressIndicator(sys.host.getContext()); bar.setIndeterminate(true); f.setMinimumHeight((int) (sys.host.st.d * 200)); f.addView(l); f.addView(bar, new android.widget.FrameLayout.LayoutParams(-1, -2)); l.setOnItemClickListener((p, v, i, x) -> { picked = true; String id = ids.get(i); dlg.dismiss(); reply("ok", obj("id", id)); }); dlg = new MaterialAlertDialogBuilder(sys.host.getContext()).setTitle(a.optString("title")).setView(f).setNegativeButton(android.R.string.cancel, null).setOnDismissListener(x -> { if (!picked) fail("AbortError", "cancelado"); }).show(); }
        @Override void command(String c, JSONObject a, byte[] d) { JSONArray l = a.optJSONArray("items"); if (l == null) return; ids.clear(); ad.clear(); for (int i = 0; i < l.length(); i++) { JSONObject o = l.optJSONObject(i); ids.add(o.optString("id")); ad.add(o.optString("text")); } } @Override void close() { picked = true; if (dlg != null) dlg.dismiss(); }
    }

    // ---- avisos
    static final class NotifyPerm extends Session {
        final boolean ask; NotifyPerm(boolean a) { ask = a; } private void tell(boolean asked) { boolean ok = Build.VERSION.SDK_INT < 33 || sys.has(Manifest.permission.POST_NOTIFICATIONS); if (!((NotificationManager) sys.c.getSystemService(Context.NOTIFICATION_SERVICE)).areNotificationsEnabled() && Build.VERSION.SDK_INT < 33) ok = false; reply("ok", obj("state", ok ? "granted" : asked ? "denied" : "default")); }
        @Override void open(JSONObject a, byte[] d) { if (ask && Build.VERSION.SDK_INT >= 33) sys.need(this, ok -> tell(true), Manifest.permission.POST_NOTIFICATIONS); else tell(ask); }
    }
    static final class Notify extends Session {
        private BroadcastReceiver rx; private String act;
        @Override void open(JSONObject a, byte[] d) {
            if (Build.VERSION.SDK_INT >= 33 && !sys.has(Manifest.permission.POST_NOTIFICATIONS)) { fail("NotAllowedError", "llama antes a Notification.requestPermission()"); return; } NotificationManager m = (NotificationManager) sys.c.getSystemService(Context.NOTIFICATION_SERVICE); boolean quiet = a.optBoolean("silent"); String ch = quiet ? "w2n-silent" : "w2n"; m.createNotificationChannel(new NotificationChannel(ch, quiet ? "Avisos sin sonido" : "Avisos", quiet ? NotificationManager.IMPORTANCE_LOW : NotificationManager.IMPORTANCE_DEFAULT));
            act = sys.c.getPackageName() + ".w2n." + id; rx = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) { if (i.getBooleanExtra("click", false)) { Activity k = sys.host.activity(); if (k != null) { Intent f = new Intent(k, k.getClass()).addFlags(Intent.FLAG_ACTIVITY_REORDER_TO_FRONT | Intent.FLAG_ACTIVITY_SINGLE_TOP); try { k.startActivity(f); } catch (RuntimeException e) { /* la actividad ya terminó */ } } reply("click"); } reply("end"); } }; ContextCompat.registerReceiver(sys.c, rx, new IntentFilter(act), ContextCompat.RECEIVER_NOT_EXPORTED);
            String tag = a.optString("tag"); tagOf = tag.isEmpty() ? "w2n" + id : tag; m.notify(tagOf, 1, new Notification.Builder(sys.c, ch).setSmallIcon(android.R.drawable.ic_dialog_info).setContentTitle(a.optString("title")).setContentText(a.optString("body")).setStyle(new Notification.BigTextStyle().bigText(a.optString("body"))).setAutoCancel(true).setContentIntent(pi(1, true)).setDeleteIntent(pi(2, false)).build()); reply("show");
        }
        private String tagOf; private PendingIntent pi(int k, boolean click) { return PendingIntent.getBroadcast(sys.c, id * 4 + k, new Intent(act).setPackage(sys.c.getPackageName()).putExtra("click", click), PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE); }
        @Override void close() { if (rx != null) { sys.c.unregisterReceiver(rx); rx = null; ((NotificationManager) sys.c.getSystemService(Context.NOTIFICATION_SERVICE)).cancel(tagOf, 1); } }
    }
    static final class Share extends Session {
        @Override void open(JSONObject a, byte[] d) throws Exception {
            Intent i = new Intent(Intent.ACTION_SEND); JSONArray f = a.optJSONArray("files"); String url = a.optString("url"), text = a.optString("text"); if (!url.isEmpty()) text = text.isEmpty() ? url : text + "\n" + url; if (!a.optString("title").isEmpty()) i.putExtra(Intent.EXTRA_SUBJECT, a.optString("title")).putExtra(Intent.EXTRA_TITLE, a.optString("title")); if (!text.isEmpty()) i.putExtra(Intent.EXTRA_TEXT, text); i.setType("text/plain");
            if (f != null && f.length() > 0 && d != null) { ArrayList<Uri> u = new ArrayList<>(); int at = 0; File dir = new File(sys.c.getCacheDir(), "w2n/share/" + id); if (!dir.mkdirs()) throw new IOException("no se pudo crear la carpeta temporal"); String type = null; for (int k = 0; k < f.length(); k++) { JSONObject o = f.getJSONObject(k); File x = new File(dir, new File(o.getString("name")).getName()); try (FileOutputStream w = new FileOutputStream(x)) { w.write(d, at, o.getInt("size")); } at += o.getInt("size"); u.add(FileProvider.getUriForFile(sys.c, sys.c.getPackageName() + ".w2n", x)); String t = o.optString("type"); type = type == null || type.equals(t) ? t : "*/*"; } i.setType(type == null || type.isEmpty() ? "*/*" : type).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION); if (u.size() == 1) i.putExtra(Intent.EXTRA_STREAM, u.get(0)); else i.setAction(Intent.ACTION_SEND_MULTIPLE).putParcelableArrayListExtra(Intent.EXTRA_STREAM, u); i.setClipData(android.content.ClipData.newRawUri("", u.get(0))); }
            sys.start(Intent.createChooser(i, null), (r, x) -> reply("ok"));  // Android no informa si la persona compartió o cerró la hoja
        }
    }
    static final class Geo extends Session implements LocationListener {
        private LocationManager m;
        @SuppressLint("MissingPermission") @Override void open(JSONObject a, byte[] d) { boolean hi = a.optBoolean("high"); String[] p = hi ? new String[]{Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION} : new String[]{Manifest.permission.ACCESS_COARSE_LOCATION}; sys.need(this, ok -> { if (!sys.has(Manifest.permission.ACCESS_COARSE_LOCATION)) { fail("NotAllowedError", "la persona no permitió la ubicación"); return; } m = (LocationManager) sys.c.getSystemService(Context.LOCATION_SERVICE); List<String> pr = new ArrayList<>(); for (String x : new String[]{LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER}) if (m.getAllProviders().contains(x) && m.isProviderEnabled(x) && (x.equals(LocationManager.NETWORK_PROVIDER) || sys.has(Manifest.permission.ACCESS_FINE_LOCATION))) pr.add(x); if (pr.isEmpty()) { m = null; fail("NotFoundError", "la ubicación está desactivada en el dispositivo"); return; } Location best = null; for (String x : pr) { Location l = m.getLastKnownLocation(x); if (l != null && (best == null || l.getTime() > best.getTime())) best = l; } if (best != null && System.currentTimeMillis() - best.getTime() <= a.optDouble("maxAge")) onLocationChanged(best); for (String x : pr) m.requestLocationUpdates(x, 1000, 0, this, Looper.getMainLooper()); }, p); }
        @Override public void onLocationChanged(Location l) { JSONObject o = obj("lat", l.getLatitude(), "lon", l.getLongitude(), "acc", l.getAccuracy(), "ts", l.getTime()); if (l.hasAltitude()) put(o, "alt", l.getAltitude()); if (l.hasVerticalAccuracy()) put(o, "altAcc", l.getVerticalAccuracyMeters()); if (l.hasBearing()) put(o, "heading", l.getBearing()); if (l.hasSpeed()) put(o, "speed", l.getSpeed()); reply("pos", o); } @Override public void onProviderDisabled(String p) { } @Override public void onProviderEnabled(String p) { } @Override public void onStatusChanged(String p, int s, Bundle b) { } @Override void close() { if (m != null) m.removeUpdates(this); }
    }
    private int awake; static final class Wake extends Session { private boolean on; @Override void open(JSONObject a, byte[] d) { on = true; if (sys.awake++ == 0) sys.host.setKeepScreenOn(true); } @Override void close() { if (on && --sys.awake == 0) sys.host.setKeepScreenOn(false); } }
    static final class Vibrate extends Session { @SuppressWarnings("deprecation") @Override void open(JSONObject a, byte[] d) { Vibrator v = (Vibrator) sys.c.getSystemService(Context.VIBRATOR_SERVICE); JSONArray l = a.optJSONArray("pattern"); if (v == null || l == null) { reply("ok"); return; } long[] t = new long[l.length() + 1]; long sum = 0; for (int i = 0; i < l.length(); i++) sum += t[i + 1] = l.optLong(i); if (sum == 0) v.cancel(); else v.vibrate(VibrationEffect.createWaveform(t, -1)); reply("ok"); } }

    // ---- controles multimedia del sistema
    static final class MSession extends Session {
        private MediaSession s; private MediaMetadata.Builder meta = new MediaMetadata.Builder(); private JSONObject last = new JSONObject(); private android.graphics.Bitmap art; private static final String CH = "w2n-media";
        @Override void open(JSONObject a, byte[] d) { s = new MediaSession(sys.host.getContext(), "w2n"); s.setCallback(new MediaSession.Callback() { private void act(String n) { reply("action", obj("name", n)); } @Override public void onPlay() { act("play"); } @Override public void onPause() { act("pause"); } @Override public void onStop() { act("stop"); } @Override public void onSkipToNext() { act("nexttrack"); } @Override public void onSkipToPrevious() { act("previoustrack"); } @Override public void onFastForward() { act("seekforward"); } @Override public void onRewind() { act("seekbackward"); } @Override public void onSeekTo(long p) { reply("action", obj("name", "seekto", "t", p / 1000.)); } }, sys.ui); }
        @Override void command(String c, JSONObject a, byte[] d) { if (c.equals("art") && d != null) art = BitmapFactory.decodeByteArray(d, 0, d.length); else last = a; meta = new MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, last.optString("title")).putString(MediaMetadata.METADATA_KEY_ARTIST, last.optString("artist")).putString(MediaMetadata.METADATA_KEY_ALBUM, last.optString("album")); if (last.has("dur")) meta.putLong(MediaMetadata.METADATA_KEY_DURATION, (long) (last.optDouble("dur") * 1000)); if (art != null) meta.putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, art); s.setMetadata(meta.build()); long f = 0; JSONArray l = last.optJSONArray("actions"); for (int i = 0; l != null && i < l.length(); i++) switch (l.optString(i)) { case "play": f |= PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PLAY_PAUSE; break; case "pause": f |= PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE; break; case "stop": f |= PlaybackState.ACTION_STOP; break; case "nexttrack": f |= PlaybackState.ACTION_SKIP_TO_NEXT; break; case "previoustrack": f |= PlaybackState.ACTION_SKIP_TO_PREVIOUS; break; case "seekforward": f |= PlaybackState.ACTION_FAST_FORWARD; break; case "seekbackward": f |= PlaybackState.ACTION_REWIND; break; case "seekto": f |= PlaybackState.ACTION_SEEK_TO; break; default: }
            String st = last.optString("state"); boolean play = st.equals("playing"); s.setPlaybackState(new PlaybackState.Builder().setActions(f).setState(play ? PlaybackState.STATE_PLAYING : st.equals("paused") ? PlaybackState.STATE_PAUSED : PlaybackState.STATE_NONE, (long) (last.optDouble("pos", 0) * 1000), (float) last.optDouble("rate", 1)).build()); s.setActive(!st.equals("none"));
            NotificationManager m = (NotificationManager) sys.c.getSystemService(Context.NOTIFICATION_SERVICE); if (st.equals("none")) { m.cancel(CH, 1); return; } if (Build.VERSION.SDK_INT >= 33 && !sys.has(Manifest.permission.POST_NOTIFICATIONS)) return; m.createNotificationChannel(new NotificationChannel(CH, "Reproducción", NotificationManager.IMPORTANCE_LOW)); m.notify(CH, 1, new Notification.Builder(sys.c, CH).setSmallIcon(android.R.drawable.ic_media_play).setLargeIcon(art).setContentTitle(last.optString("title")).setContentText(last.optString("artist")).setOngoing(play).setStyle(new Notification.MediaStyle().setMediaSession(s.getSessionToken())).build()); }
        @Override void close() { if (s != null) { s.release(); ((NotificationManager) sys.c.getSystemService(Context.NOTIFICATION_SERVICE)).cancel(CH, 1); } }
    }

    // ---- voz
    private TextToSpeech tts; private int ttsState = -2; private final List<Runnable> ttsWait = new ArrayList<>(); private static final HashMap<String, Speak> speaking = new HashMap<>();
    void withTts(Runnable r) { if (ttsState != -2) { r.run(); return; } ttsWait.add(r); if (tts == null) tts = new TextToSpeech(sysContext(), st -> ui.post(() -> { ttsState = st; for (Runnable x : new ArrayList<>(ttsWait)) x.run(); ttsWait.clear(); })); } private Context sysContext() { return c.getApplicationContext(); }
    static final class Voices extends Session { @Override void open(JSONObject a, byte[] d) { sys.withTts(() -> { JSONArray l = new JSONArray(); try { if (sys.ttsState == TextToSpeech.SUCCESS && sys.tts.getVoices() != null) { Voice def = sys.tts.getDefaultVoice(); for (Voice v : sys.tts.getVoices()) l.put(obj("id", v.getName(), "name", v.getName(), "lang", v.getLocale().toLanguageTag(), "local", !v.isNetworkConnectionRequired(), "def", def != null && v.getName().equals(def.getName()))); } } catch (RuntimeException e) { /* algunos motores de voz fallan al listar */ } reply("ok", obj("voices", l)); }); } }
    static final class Speak extends Session {
        private String text, key; private Bundle b; private boolean paused; private int from;
        @Override void open(JSONObject a, byte[] d) { sys.withTts(() -> { if (closed) return; if (sys.ttsState != TextToSpeech.SUCCESS) { fail("NotSupportedError", "synthesis-unavailable"); return; } TextToSpeech t = sys.tts; key = "w2n" + id; text = a.optString("text"); speaking.put(key, this); t.setOnUtteranceProgressListener(new UtteranceProgressListener() { private Speak s(String k) { return speaking.get(k); } @Override public void onStart(String k) { Speak s = s(k); if (s != null && s.from == 0) s.reply("start"); } @Override public void onDone(String k) { Speak s = s(k); if (s != null && !s.paused) s.reply("end"); } @SuppressWarnings("deprecation") @Override public void onError(String k) { Speak s = s(k); if (s != null) s.fail("OperationError", "synthesis-failed"); } @Override public void onRangeStart(String k, int i, int e, int fr) { Speak s = s(k); if (s != null) { s.at = s.from + i; s.reply("word", obj("i", s.at, "n", e - i)); } } }); String vid = a.optString("voice"); boolean set = false; if (!vid.isEmpty() && t.getVoices() != null) for (Voice v : t.getVoices()) if (v.getName().equals(vid)) { t.setVoice(v); set = true; } if (!set) t.setLanguage(a.optString("lang").isEmpty() ? Locale.getDefault() : Locale.forLanguageTag(a.optString("lang"))); t.setSpeechRate((float) a.optDouble("rate", 1)); t.setPitch(Math.max(.1f, (float) a.optDouble("pitch", 1))); b = new Bundle(); b.putFloat(TextToSpeech.Engine.KEY_PARAM_VOLUME, (float) a.optDouble("volume", 1)); say(); }); }
        private volatile int at; private void say() { String s = text.substring(from); if (s.trim().isEmpty()) { if (from == 0) reply("start"); reply("end"); return; } int r = sys.tts.speak(s.length() > TextToSpeech.getMaxSpeechInputLength() ? s.substring(0, TextToSpeech.getMaxSpeechInputLength()) : s, TextToSpeech.QUEUE_FLUSH, b, key); if (r != TextToSpeech.SUCCESS) fail("OperationError", "synthesis-failed"); }
        @Override void command(String c, JSONObject a, byte[] d) { if (c.equals("pause") && !paused) { paused = true; sys.tts.stop(); } else if (c.equals("resume") && paused) { paused = false; from = at; say(); } }  // Android no pausa la voz: se detiene y continúa desde la última palabra
        @Override void close() { if (key != null) speaking.remove(key); if (sys.tts != null && sys.ttsState == TextToSpeech.SUCCESS) sys.tts.stop(); }
    }
    static final class Stt extends Session implements RecognitionListener {
        private SpeechRecognizer r; private Intent in; private boolean cont, stop, begun;
        @Override void open(JSONObject a, byte[] d) { if (!SpeechRecognizer.isRecognitionAvailable(sys.c)) { fail("NotSupportedError", "este dispositivo no tiene reconocimiento de voz"); return; } sys.need(this, ok -> { if (!ok) { fail("NotAllowedError", "la persona no permitió el micrófono"); return; } cont = a.optBoolean("continuous"); r = SpeechRecognizer.createSpeechRecognizer(sys.c); r.setRecognitionListener(this); in = new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM).putExtra(RecognizerIntent.EXTRA_LANGUAGE, a.optString("lang")).putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, a.optBoolean("interim")).putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, a.optInt("max", 1)); r.startListening(in); }, Manifest.permission.RECORD_AUDIO); }
        private void results(Bundle b, boolean fin) { ArrayList<String> l = b.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION); float[] c = b.getFloatArray(SpeechRecognizer.CONFIDENCE_SCORES); if (l == null || l.isEmpty() || l.get(0).isEmpty()) return; JSONArray o = new JSONArray(); for (int i = 0; i < l.size(); i++) o.put(obj("t", l.get(i), "c", c != null && i < c.length ? c[i] : 0f)); reply("result", obj("final", fin, "alts", o)); }
        @Override public void onReadyForSpeech(Bundle b) { if (!begun) { begun = true; reply("start"); } } @Override public void onBeginningOfSpeech() { reply("speech"); } @Override public void onRmsChanged(float v) { } @Override public void onBufferReceived(byte[] b) { } @Override public void onEndOfSpeech() { } @Override public void onEvent(int t, Bundle b) { } @Override public void onPartialResults(Bundle b) { results(b, false); } @Override public void onResults(Bundle b) { results(b, true); if (cont && !stop && !closed) r.startListening(in); else reply("end"); }
        @Override public void onError(int e) { boolean none = e == SpeechRecognizer.ERROR_NO_MATCH || e == SpeechRecognizer.ERROR_SPEECH_TIMEOUT; if (none && cont && !stop && !closed) { r.startListening(in); return; } if (none && stop) { reply("end"); return; } fail(none ? "NotFoundError" : e == SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS ? "NotAllowedError" : e == SpeechRecognizer.ERROR_NETWORK || e == SpeechRecognizer.ERROR_NETWORK_TIMEOUT || e == SpeechRecognizer.ERROR_SERVER ? "NetworkError" : "OperationError", "error " + e); }
        @Override void command(String c, JSONObject a, byte[] d) { stop = true; if (r != null) r.stopListening(); } @Override void close() { if (r != null) { r.destroy(); r = null; } }
    }
    void destroy() { run(0, ".closeAll", "{}", null); if (tts != null) tts.shutdown(); io.shutdownNow(); }
}
