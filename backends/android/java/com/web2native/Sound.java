package com.web2native;

import android.media.AudioFormat;
import android.media.MediaCodec;
import android.media.MediaDataSource;
import android.media.MediaExtractor;
import android.media.MediaFormat;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** decodeAudioData: convierte MP3, AAC, FLAC, Vorbis u Opus en muestras con los decodificadores del sistema. Se ejecuta en un hilo de trabajo. */
final class Sound {
    private Sound() {}
    /** Resultado: frecuencia, canales y muestras float entrelazadas. null si el formato no es válido. */
    static byte[] decode(byte[] d) {
        MediaExtractor x = new MediaExtractor(); MediaCodec c = null;
        try {
            x.setDataSource(new MediaDataSource() { @Override public int readAt(long p, byte[] b, int o, int n) { if (p >= d.length) return -1; int k = (int) Math.min(n, d.length - p); System.arraycopy(d, (int) p, b, o, k); return k; } @Override public long getSize() { return d.length; } @Override public void close() {} });
            MediaFormat f = null; for (int i = 0; i < x.getTrackCount(); i++) { MediaFormat g = x.getTrackFormat(i); String m = g.getString(MediaFormat.KEY_MIME); if (m != null && m.startsWith("audio/")) { x.selectTrack(i); f = g; break; } } if (f == null) return null;
            c = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME)); c.configure(f, null, null, 0); c.start(); MediaCodec.BufferInfo info = new MediaCodec.BufferInfo(); ByteArrayOutputStream o = new ByteArrayOutputStream(); boolean end = false; int rate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE), ch = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT), enc = AudioFormat.ENCODING_PCM_16BIT;
            while (true) {
                if (!end) { int k = c.dequeueInputBuffer(5000); if (k >= 0) { int n = x.readSampleData(c.getInputBuffer(k), 0); if (n < 0) { c.queueInputBuffer(k, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); end = true; } else { c.queueInputBuffer(k, 0, n, x.getSampleTime(), 0); x.advance(); } } }
                int k = c.dequeueOutputBuffer(info, 5000); if (k == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) { MediaFormat g = c.getOutputFormat(); rate = g.getInteger(MediaFormat.KEY_SAMPLE_RATE); ch = g.getInteger(MediaFormat.KEY_CHANNEL_COUNT); if (g.containsKey(MediaFormat.KEY_PCM_ENCODING)) enc = g.getInteger(MediaFormat.KEY_PCM_ENCODING); continue; } if (k < 0) continue;
                ByteBuffer b = c.getOutputBuffer(k).order(ByteOrder.nativeOrder()); b.position(info.offset).limit(info.offset + info.size); ByteBuffer w = ByteBuffer.allocate(enc == AudioFormat.ENCODING_PCM_FLOAT ? info.size : info.size * 2).order(ByteOrder.LITTLE_ENDIAN); if (enc == AudioFormat.ENCODING_PCM_FLOAT) w.put(b); else while (b.remaining() > 1) w.putFloat(b.getShort() / 32768f); o.write(w.array(), 0, w.position()); c.releaseOutputBuffer(k, false); if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) break;
            }
            byte[] h = new Data.Writer().i(rate).i(ch).done(), r = new byte[8 + o.size()]; System.arraycopy(h, 0, r, 0, 8); System.arraycopy(o.toByteArray(), 0, r, 8, o.size()); return r;
        } catch (IOException | RuntimeException e) { return null; } finally { if (c != null) { try { c.stop(); } catch (RuntimeException ignored) { /* ya estaba detenido */ } c.release(); } x.release(); }
    }
}
