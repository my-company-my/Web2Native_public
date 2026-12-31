package com.web2native;

import android.Manifest;
import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.ImageFormat;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.AudioAttributes;
import android.media.AudioDeviceInfo;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.Image;
import android.media.ImageReader;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaDataSource;
import android.media.MediaFormat;
import android.media.MediaMuxer;
import android.media.MediaPlayer;
import android.media.MediaRecorder;
import android.media.PlaybackParams;
import android.media.audiofx.AcousticEchoCanceler;
import android.media.audiofx.AutomaticGainControl;
import android.media.audiofx.NoiseSuppressor;
import android.net.Uri;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Size;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayDeque;
import java.util.Collections;
import java.util.HashMap;
import java.util.Locale;
import org.json.JSONArray;
import org.json.JSONObject;

/** Micrófono, cámara, grabación en MP4 y reproducción de audio y video. */
final class Media {
    static final class Devs extends Sys.Session {
        @Override void open(JSONObject a, byte[] d) throws Exception { JSONArray l = new JSONArray(); boolean mic = sys.has(Manifest.permission.RECORD_AUDIO), cam = sys.has(Manifest.permission.CAMERA); AudioManager m = (AudioManager) sys.c.getSystemService(Context.AUDIO_SERVICE); for (AudioDeviceInfo i : m.getDevices(AudioManager.GET_DEVICES_ALL)) { if (i.getType() == AudioDeviceInfo.TYPE_TELEPHONY) continue; l.put(Sys.obj("id", mic ? "a" + i.getId() : "", "kind", i.isSource() ? "audioinput" : "audiooutput", "label", mic ? i.getProductName().toString() : "")); }
            CameraManager c = (CameraManager) sys.c.getSystemService(Context.CAMERA_SERVICE); if (c != null) for (String i : c.getCameraIdList()) { Integer f = c.getCameraCharacteristics(i).get(CameraCharacteristics.LENS_FACING); l.put(Sys.obj("id", cam ? "c" + i : "", "kind", "videoinput", "label", !cam ? "" : f != null && f == CameraCharacteristics.LENS_FACING_FRONT ? "Cámara frontal " + i : f != null && f == CameraCharacteristics.LENS_FACING_BACK ? "Cámara trasera " + i : "Cámara " + i)); } reply("ok", Sys.obj("devices", l)); }
    }

    static final class Capture extends Sys.Session {
        private AudioRecord rec; private CameraDevice cam; private ImageReader rd; private HandlerThread th; private JSONObject ra, rv; private boolean wantA, wantV;
        @Override void open(JSONObject a, byte[] d) { JSONObject au = a.optJSONObject("audio"), vi = a.optJSONObject("video"); wantA = au != null; wantV = vi != null; String[] p = wantA && wantV ? new String[]{Manifest.permission.RECORD_AUDIO, Manifest.permission.CAMERA} : new String[]{wantA ? Manifest.permission.RECORD_AUDIO : Manifest.permission.CAMERA}; sys.need(this, ok -> { if (!ok) { fail("NotAllowedError", "la persona no permitió " + (wantA && wantV ? "el micrófono o la cámara" : wantA ? "el micrófono" : "la cámara")); return; } if (wantA) mic(au); if (wantV) camera(vi); ready(); }, p); }
        private synchronized void ready() { if (wantA && ra == null || wantV && rv == null) return; JSONObject r = new JSONObject(); if (ra != null) Sys.put(r, "audio", ra); if (rv != null) Sys.put(r, "video", rv); reply("ready", r); if (rec != null && !closed) { rec.startRecording(); Thread t = new Thread(this::pump, "w2n-mic"); t.setPriority(Thread.MAX_PRIORITY); t.setDaemon(true); t.start(); } }
        @SuppressLint("MissingPermission") private void mic(JSONObject o) throws IOException {
            boolean fx = o.optBoolean("echo") || o.optBoolean("noise"); int src = fx ? MediaRecorder.AudioSource.VOICE_COMMUNICATION : MediaRecorder.AudioSource.UNPROCESSED; AudioManager m = (AudioManager) sys.c.getSystemService(Context.AUDIO_SERVICE); if (!fx && !"true".equals(m.getProperty(AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED))) src = MediaRecorder.AudioSource.VOICE_RECOGNITION; int rate = o.optInt("rate"); if (rate < 8000 || rate > 192000) rate = 48000; int ch = o.optInt("channels") >= 2 ? 2 : 1;
            for (int c = ch; c >= 1 && rec == null; c--) for (int r : new int[]{rate, 48000, 44100, 16000}) { int mask = c == 2 ? AudioFormat.CHANNEL_IN_STEREO : AudioFormat.CHANNEL_IN_MONO, min = AudioRecord.getMinBufferSize(r, mask, AudioFormat.ENCODING_PCM_FLOAT); if (min <= 0) continue; AudioRecord x = new AudioRecord.Builder().setAudioSource(src).setAudioFormat(new AudioFormat.Builder().setSampleRate(r).setChannelMask(mask).setEncoding(AudioFormat.ENCODING_PCM_FLOAT).build()).setBufferSizeInBytes(Math.max(min, r / 50 * 4 * c * 4)).build(); if (x.getState() != AudioRecord.STATE_INITIALIZED) { x.release(); continue; } rec = x; break; } if (rec == null) { fail("NotReadableError", "no se pudo abrir el micrófono"); return; }
            String dev = o.optString("device"), label = "Micrófono"; for (AudioDeviceInfo i : m.getDevices(AudioManager.GET_DEVICES_INPUTS)) if (dev.equals("a" + i.getId())) { rec.setPreferredDevice(i); label = i.getProductName().toString(); } int s = rec.getAudioSessionId(); if (AcousticEchoCanceler.isAvailable()) { AcousticEchoCanceler e = AcousticEchoCanceler.create(s); if (e != null) e.setEnabled(o.optBoolean("echo")); } if (NoiseSuppressor.isAvailable()) { NoiseSuppressor e = NoiseSuppressor.create(s); if (e != null) e.setEnabled(o.optBoolean("noise")); } if (AutomaticGainControl.isAvailable()) { AutomaticGainControl e = AutomaticGainControl.create(s); if (e != null) e.setEnabled(o.optBoolean("gain")); }
            ra = Sys.obj("label", label, "device", dev, "rate", rec.getSampleRate(), "channels", rec.getChannelCount(), "echo", o.optBoolean("echo"), "noise", o.optBoolean("noise"), "gain", o.optBoolean("gain"));
        }
        private void pump() { AudioRecord r = rec; float[] f = new float[r.getSampleRate() / 100 * r.getChannelCount()]; while (!closed) { int n = r.read(f, 0, f.length, AudioRecord.READ_BLOCKING); if (n < 0) { fail("NotReadableError", "el micrófono dejó de responder"); break; } ByteBuffer b = ByteBuffer.allocate(n * 4).order(ByteOrder.LITTLE_ENDIAN); b.asFloatBuffer().put(f, 0, n); reply("pcm", null, b.array()); } r.stop(); r.release(); }
        @SuppressLint("MissingPermission") @SuppressWarnings("deprecation") private void camera(JSONObject o) throws Exception {
            CameraManager m = (CameraManager) sys.c.getSystemService(Context.CAMERA_SERVICE); String want = o.optString("device"), face = o.optString("facing"), pick = null; for (String i : m.getCameraIdList()) { Integer f = m.getCameraCharacteristics(i).get(CameraCharacteristics.LENS_FACING); boolean front = f != null && f == CameraCharacteristics.LENS_FACING_FRONT; if (want.equals("c" + i)) { pick = i; break; } if (want.isEmpty() && pick == null && front == !face.equals("environment")) pick = i; } if (pick == null && m.getCameraIdList().length > 0) pick = m.getCameraIdList()[0]; if (pick == null) { fail("NotFoundError", "no hay cámara"); return; }
            CameraCharacteristics k = m.getCameraCharacteristics(pick); StreamConfigurationMap map = k.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP); Size best = null; int w = o.optInt("w"), h = o.optInt("h"); double err = 1e18; for (Size s : map.getOutputSizes(ImageFormat.YUV_420_888)) { double e = Math.abs(s.getWidth() - w) + Math.abs(s.getHeight() - h); if (e < err) { err = e; best = s; } } Size z = best; Integer so = k.get(CameraCharacteristics.SENSOR_ORIENTATION), lf = k.get(CameraCharacteristics.LENS_FACING); boolean front = lf != null && lf == CameraCharacteristics.LENS_FACING_FRONT; int disp = ((WindowManager) sys.host.getContext().getSystemService(Context.WINDOW_SERVICE)).getDefaultDisplay().getRotation() * 90, rot = ((so == null ? 0 : so) + (front ? disp : -disp) + 360) % 360;
            th = new HandlerThread("w2n-cam"); th.start(); Handler hh = new Handler(th.getLooper()); rd = ImageReader.newInstance(z.getWidth(), z.getHeight(), ImageFormat.YUV_420_888, 3); boolean turn = rot % 180 != 0; int W = turn ? z.getHeight() : z.getWidth(), H = turn ? z.getWidth() : z.getHeight(); rd.setOnImageAvailableListener(r -> { try (Image i = r.acquireLatestImage()) { if (i != null && !closed) reply("frame", Sys.obj("w", W, "h", H), rgba(i, rot, W, H)); } catch (IllegalStateException e) { /* la cámara se cerró */ } }, hh); JSONObject info = Sys.obj("label", front ? "Cámara frontal" : "Cámara trasera", "device", "c" + pick, "w", W, "h", H, "fps", o.optInt("fps", 30), "facing", front ? "user" : "environment");
            m.openCamera(pick, new CameraDevice.StateCallback() { @Override public void onOpened(CameraDevice c) { cam = c; if (closed) { c.close(); return; } try { c.createCaptureSession(Collections.singletonList(rd.getSurface()), new CameraCaptureSession.StateCallback() { @Override public void onConfigured(CameraCaptureSession s) { try { CaptureRequest.Builder b = c.createCaptureRequest(CameraDevice.TEMPLATE_RECORD); b.addTarget(rd.getSurface()); s.setRepeatingRequest(b.build(), null, hh); sys.ui.post(() -> { rv = info; ready(); }); } catch (Exception e) { fail("NotReadableError", e.getMessage()); } } @Override public void onConfigureFailed(CameraCaptureSession s) { fail("NotReadableError", "la cámara rechazó la configuración"); } }, hh); } catch (Exception e) { fail("NotReadableError", e.getMessage()); } } @Override public void onDisconnected(CameraDevice c) { c.close(); fail("NotReadableError", "otra app usa la cámara"); } @Override public void onError(CameraDevice c, int e) { c.close(); fail("NotReadableError", "error de cámara " + e); } }, hh);
        }
        /** YUV 4:2:0 (BT.601, rango completo) a RGBA, con el giro del sensor. */
        static byte[] rgba(Image i, int rot, int W, int H) {
            Image.Plane[] p = i.getPlanes(); ByteBuffer Y = p[0].getBuffer(), U = p[1].getBuffer(), V = p[2].getBuffer(); int ys = p[0].getRowStride(), us = p[1].getRowStride(), up = p[1].getPixelStride(), w = i.getWidth(), h = i.getHeight(); byte[] y = new byte[Y.remaining()], u = new byte[U.remaining()], v = new byte[V.remaining()], o = new byte[W * H * 4]; Y.get(y); U.get(u); V.get(v);
            for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) { int a = y[r * ys + c] & 255, q = (r >> 1) * us + (c >> 1) * up, d = (u[q] & 255) - 128, e = (v[q] & 255) - 128; int x = rot == 90 ? h - 1 - r : rot == 180 ? w - 1 - c : rot == 270 ? r : c, z = rot == 90 ? c : rot == 180 ? h - 1 - r : rot == 270 ? w - 1 - c : r, k = (z * W + x) * 4; o[k] = cl(a + (359 * e >> 8)); o[k + 1] = cl(a - (88 * d + 183 * e >> 8)); o[k + 2] = cl(a + (454 * d >> 8)); o[k + 3] = -1; } return o;
        }
        private static byte cl(int v) { return (byte) (v < 0 ? 0 : v > 255 ? 255 : v); }
        @Override void close() { if (cam != null) cam.close(); if (rd != null) rd.close(); if (th != null) th.quitSafely(); if (rec != null && rec.getRecordingState() == AudioRecord.RECORDSTATE_STOPPED) rec.release(); }
    }

    /** MP4 con H.264 y AAC. MediaMuxer necesita un archivo; al terminar se entrega completo. */
    static final class Recorder extends Sys.Session {
        private HandlerThread th; private Handler h; private MediaCodec ac, vc; private MediaMuxer mx; private File file; private int at = -1, vt = -1, rate, ch, w, hgt; private long an, v0 = -1, lastV = -1; private boolean started, stopping; private final ArrayDeque<Object[]> early = new ArrayDeque<>();
        @Override void open(JSONObject a, byte[] d) throws Exception {
            file = File.createTempFile("w2n", ".mp4", sys.c.getCacheDir()); mx = new MediaMuxer(file.getPath(), MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4); JSONObject au = a.optJSONObject("audio"), vi = a.optJSONObject("video"); th = new HandlerThread("w2n-rec"); th.start(); h = new Handler(th.getLooper());
            if (au != null) { rate = au.getInt("rate"); ch = Math.min(2, au.getInt("channels")); MediaFormat f = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, rate, ch); f.setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC); f.setInteger(MediaFormat.KEY_BIT_RATE, au.optInt("bps", 128000)); f.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 65536); ac = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC); ac.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE); ac.start(); }
            if (vi != null) { w = vi.getInt("w"); hgt = vi.getInt("h"); MediaFormat f = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, w, hgt); f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible); f.setInteger(MediaFormat.KEY_BIT_RATE, vi.optInt("bps", 2500000)); f.setInteger(MediaFormat.KEY_FRAME_RATE, Math.max(1, vi.optInt("fps", 30))); f.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2); vc = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC); vc.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE); vc.start(); } reply("start");
        }
        private void drain(MediaCodec c, boolean audio, boolean end) {
            MediaCodec.BufferInfo b = new MediaCodec.BufferInfo(); long until = System.currentTimeMillis() + 5000; for (;;) { int i = c.dequeueOutputBuffer(b, end ? 10000 : 0); if (i == MediaCodec.INFO_TRY_AGAIN_LATER) { if (!end || System.currentTimeMillis() > until) return; continue; } if (i == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) { int t = mx.addTrack(c.getOutputFormat()); if (audio) at = t; else vt = t; begin(); continue; } if (i < 0) continue; ByteBuffer o = c.getOutputBuffer(i); if ((b.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) == 0 && b.size > 0 && o != null) { o.position(b.offset).limit(b.offset + b.size); if (started) mx.writeSampleData(audio ? at : vt, o, b); else { ByteBuffer k = ByteBuffer.allocate(b.size); k.put(o).flip(); MediaCodec.BufferInfo q = new MediaCodec.BufferInfo(); q.set(0, b.size, b.presentationTimeUs, b.flags); early.add(new Object[]{audio, k, q}); } } c.releaseOutputBuffer(i, false); if ((b.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) return; }
        }
        private void begin() { if (started || ac != null && at < 0 && !stopping || vc != null && vt < 0 && !stopping) return; mx.start(); started = true; for (Object[] e; (e = early.poll()) != null; ) { int t = (Boolean) e[0] ? at : vt; if (t >= 0) mx.writeSampleData(t, (ByteBuffer) e[1], (MediaCodec.BufferInfo) e[2]); } }
        private void audio(byte[] d, int inCh) { ByteBuffer f = ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN); int frames = d.length / 4 / inCh, k = 0; while (k < frames) { int i = ac.dequeueInputBuffer(100000); if (i < 0) { drain(ac, true, false); continue; } ByteBuffer b = ac.getInputBuffer(i); b.order(ByteOrder.LITTLE_ENDIAN); int n = Math.min(frames - k, b.remaining() / 2 / ch); long t = an * 1000000 / rate; for (int j = 0; j < n; j++, k++) for (int c = 0; c < ch; c++) b.putShort((short) (Math.max(-1, Math.min(1, f.getFloat((k * inCh + Math.min(c, inCh - 1)) * 4))) * 32767)); an += n; ac.queueInputBuffer(i, 0, n * 2 * ch, t, 0); drain(ac, true, false); } }
        private void video(byte[] d, int sw, int sh, double ms) { int i = vc.dequeueInputBuffer(100000); if (i < 0) { drain(vc, false, false); return; } long t = (long) (ms * 1000); if (t <= lastV) t = lastV + 1; lastV = t; Image m = vc.getInputImage(i); if (m == null) { vc.queueInputBuffer(i, 0, 0, t, 0); return; } Image.Plane[] p = m.getPlanes(); ByteBuffer Y = p[0].getBuffer(), U = p[1].getBuffer(), V = p[2].getBuffer(); int ys = p[0].getRowStride(), yp = p[0].getPixelStride(), us = p[1].getRowStride(), up = p[1].getPixelStride(), vs = p[2].getRowStride(), vp = p[2].getPixelStride(); for (int y = 0; y < hgt; y++) for (int x = 0; x < w; x++) { int q = (Math.min(sh - 1, y * sh / hgt) * sw + Math.min(sw - 1, x * sw / w)) * 4, r = d[q] & 255, g = d[q + 1] & 255, b = d[q + 2] & 255; Y.put(y * ys + x * yp, (byte) ((66 * r + 129 * g + 25 * b + 128 >> 8) + 16)); if ((x & 1) == 0 && (y & 1) == 0) { U.put((y >> 1) * us + (x >> 1) * up, (byte) ((-38 * r - 74 * g + 112 * b + 128 >> 8) + 128)); V.put((y >> 1) * vs + (x >> 1) * vp, (byte) ((112 * r - 94 * g - 18 * b + 128 >> 8) + 128)); } } vc.queueInputBuffer(i, 0, w * hgt * 3 / 2, t, 0); drain(vc, false, false); }
        @Override void command(String c, JSONObject a, byte[] d) { h.post(() -> { try { if (closed || stopping) return; if (c.equals("pcm") && ac != null && d != null) audio(d, a.optInt("ch", ch)); else if (c.equals("frame") && vc != null && d != null) video(d, a.getInt("w"), a.getInt("h"), a.optDouble("t")); else if (c.equals("stop")) finish(); } catch (Exception e) { fail("OperationError", e.toString()); } }); }
        private void finish() throws IOException { stopping = true; for (MediaCodec c : new MediaCodec[]{ac, vc}) if (c != null) { int i = c.dequeueInputBuffer(1000000); if (i >= 0) c.queueInputBuffer(i, 0, 0, c == ac ? an * 1000000 / rate : lastV + 1, MediaCodec.BUFFER_FLAG_END_OF_STREAM); drain(c, c == ac, true); } if (!started && (at >= 0 || vt >= 0)) begin(); byte[] o = new byte[0]; if (started) { mx.stop(); try (RandomAccessFile f = new RandomAccessFile(file, "r")) { o = new byte[(int) f.length()]; f.readFully(o); } } reply("ok", null, o); }
        @Override void close() { Runnable r = () -> { for (MediaCodec c : new MediaCodec[]{ac, vc}) if (c != null) c.release(); try { if (mx != null) mx.release(); } catch (IllegalStateException e) { /* sin pistas */ } if (file != null) file.delete(); if (th != null) th.quitSafely(); }; if (h != null) h.post(r); else r.run(); }
    }

    /** Reproductor de <audio> y <video>. Con una vista usa TextureView; sin ella, un ImageReader guarda el último cuadro. */
    static final class Player extends Sys.Session {
        private MediaPlayer p; private boolean ready, play, over, loop; private float vol = 1, rate = 1; private int vw, vh; private W2NBox box; private Screen scr; private ImageReader off; private Bitmap still; private double pending = -1; private final Runnable tick = new Runnable() { @Override public void run() { if (closed) return; if (ready) { time(); if (scr != null) scr.update(); } if (play && !over) sys.ui.postDelayed(this, 200); } };
        @Override void open(JSONObject a, byte[] d) throws Exception {
            p = new MediaPlayer(); p.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_UNKNOWN).build()); if (a.has("url")) p.setDataSource(sys.c, Uri.parse(a.getString("url"))); else p.setDataSource(new MediaDataSource() { @Override public int readAt(long at, byte[] b, int o, int n) { if (at >= d.length) return -1; n = (int) Math.min(n, d.length - at); System.arraycopy(d, (int) at, b, o, n); return n; } @Override public long getSize() { return d.length; } @Override public void close() { } });
            p.setOnPreparedListener(m -> { ready = true; vw = m.getVideoWidth(); vh = m.getVideoHeight(); surface(); int t = m.getDuration(); reply("meta", Sys.obj("dur", t < 0 ? null : (Object) (t / 1000.), "w", vw, "h", vh)); apply(); if (pending >= 0) { seek(pending); pending = -1; } if (play) start(); if (scr != null) scr.update(); }); p.setOnVideoSizeChangedListener((m, w, h) -> { if (w == vw && h == vh) return; vw = w; vh = h; reply("size", Sys.obj("w", w, "h", h)); if (scr != null) scr.place(); }); p.setOnCompletionListener(m -> { over = true; play = false; time(); reply("state", Sys.obj("s", "ended")); if (scr != null) scr.update(); }); p.setOnSeekCompleteListener(m -> { time(); reply("state", Sys.obj("s", "seeked")); }); p.setOnInfoListener((m, w, x) -> { if (w == MediaPlayer.MEDIA_INFO_BUFFERING_START) reply("state", Sys.obj("s", "waiting")); else if (w == MediaPlayer.MEDIA_INFO_BUFFERING_END) reply("state", Sys.obj("s", "playing")); else if (w == MediaPlayer.MEDIA_INFO_VIDEO_RENDERING_START) reply("state", Sys.obj("s", "frame")); return false; }); p.setOnBufferingUpdateListener((m, x) -> reply("buffer", Sys.obj("p", x / 100.))); p.setOnErrorListener((m, w, x) -> { fail(x == MediaPlayer.MEDIA_ERROR_UNSUPPORTED || x == MediaPlayer.MEDIA_ERROR_MALFORMED || !ready ? "NotSupportedError" : "NetworkError", "el sistema no pudo reproducir el archivo (" + w + ", " + x + ")"); return true; }); p.prepareAsync();
        }
        private void time() { reply("time", Sys.obj("t", p.getCurrentPosition() / 1000.)); } private void apply() { p.setLooping(loop); p.setVolume(vol, vol); if (ready && p.isPlaying()) speed(); } private void speed() { try { p.setPlaybackParams(new PlaybackParams().setSpeed(rate)); } catch (RuntimeException e) { android.util.Log.w("w2n", "velocidad no admitida: " + rate); } }
        private void start() { over = false; p.start(); speed(); reply("state", Sys.obj("s", "playing")); sys.ui.removeCallbacks(tick); sys.ui.post(tick); } private void seek(double t) { over = false; p.seekTo((long) (t * 1000), MediaPlayer.SEEK_CLOSEST); }
        void toggle() { try { command(play ? "pause" : "play", new JSONObject(), null); } catch (RuntimeException e) { fail("OperationError", e.toString()); } if (scr != null) scr.update(); }
        @Override void command(String c, JSONObject a, byte[] d) { switch (c) { case "play": play = true; if (ready) start(); break; case "pause": play = false; if (ready && p.isPlaying()) p.pause(); if (ready) time(); reply("state", Sys.obj("s", "paused")); break; case "seek": if (ready) seek(a.optDouble("t")); else pending = a.optDouble("t"); break; case "set": vol = a.optBoolean("muted") ? 0 : (float) a.optDouble("volume", 1); rate = (float) a.optDouble("rate", 1); loop = a.optBoolean("loop"); apply(); break; case "view": view(sys.host.boxes.get(a.optInt("id")), a.optBoolean("controls")); break; default: } if (scr != null) scr.update(); }
        private void view(W2NBox b, boolean controls) { if (scr != null && (b != box)) { box.setMedia(null); scr = null; } box = b; if (b != null) { if (scr == null) { scr = new Screen(b.getContext(), this); b.setMedia(scr); } scr.controls(controls); } surface(); }
        private void surface() { if (p == null || closed) return; if (scr != null) { if (off != null) { off.close(); off = null; } p.setSurface(scr.surface); } else if (ready && vw > 0 && off == null) { off = ImageReader.newInstance(vw, vh, PixelFormat.RGBA_8888, 3); p.setSurface(off.getSurface()); } else if (off == null) p.setSurface(null); }
        /** Último cuadro, para drawImage() y texImage2D(). */
        Bitmap frame() { if (scr != null) { Bitmap b = vw > 0 ? scr.tex.getBitmap(vw, vh) : null; return b == null ? still : (still = b); } if (off != null) try (Image i = off.acquireLatestImage()) { if (i != null) { Image.Plane q = i.getPlanes()[0]; int st = q.getRowStride() / 4; Bitmap b = Bitmap.createBitmap(st, vh, Bitmap.Config.ARGB_8888); b.copyPixelsFromBuffer(q.getBuffer()); still = st == vw ? b : Bitmap.createBitmap(b, 0, 0, vw, vh); } } catch (IllegalStateException e) { /* el reproductor cambió de superficie */ } return still; }
        @Override void close() { sys.ui.removeCallbacks(tick); if (p != null) { p.release(); p = null; } if (box != null) box.setMedia(null); if (off != null) off.close(); }
    }
    /** Imagen del video y controles de Material. */
    @SuppressLint("ViewConstructor") static final class Screen extends FrameLayout implements TextureView.SurfaceTextureListener {
        final TextureView tex; Surface surface; private final Player p; private LinearLayout bar; private ImageButton btn, mute; private SeekBar seek; private TextView lab; private boolean drag, muted; int fit = 1;
        Screen(Context c, Player p) { super(c); this.p = p; tex = new TextureView(c); tex.setOpaque(false); tex.setSurfaceTextureListener(this); addView(tex, new LayoutParams(-1, -1)); }
        @Override public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) { surface = new Surface(s); p.surface(); } @Override public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) { } @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture s) { Surface o = surface; surface = null; p.surface(); if (o != null) o.release(); return true; } @Override public void onSurfaceTextureUpdated(SurfaceTexture s) { }
        void place() { requestLayout(); }
        @Override protected void onLayout(boolean ch, int l, int t, int r, int b) { super.onLayout(ch, l, t, r, b); int W = r - l, H = b - t; if (p.vw <= 0 || p.vh <= 0 || W <= 0 || H <= 0) return; float s = fit == 0 ? 0 : fit == 2 ? Math.max((float) W / p.vw, (float) H / p.vh) : fit == 3 ? p.box == null ? 1 : p.box.st().d : Math.min((float) W / p.vw, (float) H / p.vh); int w = s == 0 ? W : Math.round(p.vw * s), h = s == 0 ? H : Math.round(p.vh * s); tex.layout((W - w) / 2, (H - h) / 2, (W - w) / 2 + w, (H - h) / 2 + h); }
        void controls(boolean on) { if (on == (bar != null)) return; if (!on) { removeView(bar); bar = null; return; } Context c = getContext(); int m = Math.round(8 * getResources().getDisplayMetrics().density); bar = new LinearLayout(c); bar.setGravity(Gravity.CENTER_VERTICAL); bar.setPadding(m, 0, m, 0); boolean over = p.vw > 0 || getHeight() > m * 12; android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable(); g.setColor(over ? 0xB0000000 : com.google.android.material.color.MaterialColors.getColor(this, com.google.android.material.R.attr.colorSurfaceVariant)); g.setCornerRadius(over ? 0 : m * 4); bar.setBackground(g); int ink = over ? Color.WHITE : com.google.android.material.color.MaterialColors.getColor(this, com.google.android.material.R.attr.colorOnSurfaceVariant); btn = icon(android.R.drawable.ic_media_play, ink, "Reproducir", v -> p.toggle()); seek = new SeekBar(c); seek.setContentDescription("Posición"); seek.setMax(1000); seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() { @Override public void onProgressChanged(SeekBar s, int v, boolean user) { if (user && p.ready) p.seek(v / 1000. * p.p.getDuration() / 1000); } @Override public void onStartTrackingTouch(SeekBar s) { drag = true; } @Override public void onStopTrackingTouch(SeekBar s) { drag = false; } }); lab = new TextView(c); lab.setTextColor(ink); lab.setTextSize(12); mute = icon(android.R.drawable.ic_lock_silent_mode_off, ink, "Silenciar", v -> { muted = !muted; p.reply("user", Sys.obj("muted", muted)); }); bar.addView(btn); bar.addView(seek, new LinearLayout.LayoutParams(0, -2, 1)); bar.addView(lab); bar.addView(mute); addView(bar, new LayoutParams(-1, Math.round(48 * getResources().getDisplayMetrics().density), Gravity.BOTTOM)); update(); }
        private ImageButton icon(int r, int ink, String label, OnClickListener f) { ImageButton b = new ImageButton(getContext()); b.setImageResource(r); b.setColorFilter(ink); b.setBackgroundColor(0); b.setContentDescription(label); b.setOnClickListener(f); return b; }
        private static String mmss(int ms) { int s = Math.max(0, ms / 1000); return s >= 3600 ? String.format(Locale.ROOT, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : String.format(Locale.ROOT, "%d:%02d", s / 60, s % 60); }
        void update() { if (bar == null) return; boolean on = p.play && !p.over; btn.setImageResource(on ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play); btn.setContentDescription(on ? "Pausar" : "Reproducir"); int d = p.ready ? p.p.getDuration() : 0, t = p.ready ? p.p.getCurrentPosition() : 0; if (!drag) seek.setProgress(d > 0 ? (int) (1000L * t / d) : 0); lab.setText(mmss(t) + " / " + (d > 0 ? mmss(d) : "--:--")); }
    }
}
