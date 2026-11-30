package com.shute.sonic64;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.media.MediaPlayer;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.Process;
import android.widget.Toast;
import java.io.File;

/**
 * Sonido de SRB2 en Android.
 *  - EFECTOS: los mezcla el motor (C, platform/snd_mixer.c). Un hilo de esta clase los pide con Native.audio()
 *    y los manda al altavoz con un AudioTrack; el propio AudioTrack marca el ritmo (write() espera a que haya sitio).
 *  - MUSICA: el motor deja el MIDI en music_N.mid (en la carpeta de datos) y avisa con ordenes de texto que se
 *    leen con Native.music(): "P N L" tocar (L=1 en bucle), "S" parar, "A" pausa, "R" seguir, "V v" volumen 0..31.
 *    Las toca MediaPlayer, que sabe tocar MIDI en Android.
 * Si algo falla (sin altavoz, sin MIDI en ese movil...) el juego sigue sin ese sonido; nada de aqui puede tirar el juego.
 */
public class Audio implements Runnable {
    static final int RATE = 44100;     // igual que PORT_AUDIO_RATE en platform/port.h
    static final int FRAMES = 512;     // fotogramas estereo por vuelta (unos 12 ms)

    private final Context ctx;
    private final File dir;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private volatile boolean stop;
    private AudioTrack track;
    private Thread thread;
    private HandlerThread mThread;
    private Handler mh;

    // lo siguiente solo se toca desde el hilo de la musica (mh)
    private MediaPlayer mp;
    private float mvol = 0.7f;
    private boolean gamePaused, appPaused, failedShown;

    public Audio(Context ctx, File dir) {
        this.ctx = ctx;
        this.dir = dir;
    }

    public void start() {
        mThread = new HandlerThread("srb2-musica");
        mThread.start();
        mh = new Handler(mThread.getLooper());
        try {
            track = makeTrack();
        } catch (Throwable t) {
            track = null;      // sin altavoz no hay efectos, pero la musica y el juego siguen
        }
        thread = new Thread(this, "srb2-audio");
        thread.setDaemon(true);
        thread.start();
    }

    private static AudioTrack makeTrack() {
        int min = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_16BIT);
        int bytes = Math.max(min, FRAMES * 4 * 4);
        if (Build.VERSION.SDK_INT >= 23) {
            AudioTrack.Builder b = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build())
                    .setAudioFormat(new AudioFormat.Builder()
                            .setSampleRate(RATE)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .build())
                    .setBufferSizeInBytes(bytes)
                    .setTransferMode(AudioTrack.MODE_STREAM);
            if (Build.VERSION.SDK_INT >= 26) b.setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY);
            return b.build();
        }
        return new AudioTrack(AudioManager.STREAM_MUSIC, RATE, AudioFormat.CHANNEL_OUT_STEREO,
                AudioFormat.ENCODING_PCM_16BIT, bytes, AudioTrack.MODE_STREAM);
    }

    private static void sleep(int ms) {
        try { Thread.sleep(ms); } catch (Throwable t) { /* nada */ }
    }

    /** Hilo de audio: pide efectos al motor y los escribe en el AudioTrack; de paso, reparte las ordenes de musica. */
    @Override public void run() {
        try { Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_AUDIO); } catch (Throwable t) { /* nada */ }
        short[] buf = new short[FRAMES * 2];
        boolean playing = false;
        while (!stop) {
            pollMusic();
            AudioTrack t = track;
            if (t == null) { sleep(12); continue; }
            if (!playing) {
                try { t.play(); playing = true; } catch (Throwable e) { track = null; continue; }
            }
            Native.audio(buf, FRAMES);
            int off = 0;
            while (off < buf.length && !stop) {
                int n;
                try { n = t.write(buf, off, buf.length - off); } catch (Throwable e) { n = -1; }
                if (n < 0) { sleep(20); break; }          // error del altavoz: se reintenta en la vuelta siguiente
                if (n == 0) sleep(5);                     // por si write() no esperase: no gastar bateria dando vueltas
                off += n;
            }
        }
    }

    private void pollMusic() {
        String c;
        while ((c = Native.music()) != null) {
            final String cmd = c;
            mh.post(new Runnable() {
                @Override public void run() { music(cmd); }
            });
        }
    }

    /** Ejecuta una orden de musica (en el hilo de la musica). */
    private void music(String c) {
        try {
            char k = c.charAt(0);
            if (k == 'P') {
                String[] p = c.split(" ");
                int n = Integer.parseInt(p[1]);
                boolean loop = p.length > 2 && p[2].equals("1");
                stopMusic();
                gamePaused = false;
                MediaPlayer m = new MediaPlayer();
                try {
                    m.setOnErrorListener(new MediaPlayer.OnErrorListener() {
                        @Override public boolean onError(MediaPlayer player, int what, int extra) {
                            musicFailed("error " + what + "/" + extra);
                            return true;
                        }
                    });
                    m.setDataSource(new File(dir, "music_" + n + ".mid").getAbsolutePath());
                    m.setLooping(loop);
                    m.setVolume(mvol, mvol);
                    m.prepare();
                } catch (Throwable t) {
                    try { m.release(); } catch (Throwable t2) { /* nada */ }
                    musicFailed(t.toString());
                    return;
                }
                mp = m;
                if (!appPaused) m.start();
            } else if (k == 'S') {
                stopMusic();
            } else if (k == 'A') {
                gamePaused = true;
                if (mp != null && mp.isPlaying()) mp.pause();
            } else if (k == 'R') {
                gamePaused = false;
                if (mp != null && !appPaused && !mp.isPlaying()) mp.start();
            } else if (k == 'V') {
                int v = Integer.parseInt(c.substring(1).trim());
                // curva de raiz cuadrada (el oido no es lineal) y algo mas baja que los efectos:
                // con el volumen por defecto del juego (15 de 31) queda en el 56 %, y el maximo en el 80 %
                mvol = 0.8f * (float) Math.sqrt(Math.max(0, Math.min(31, v)) / 31.0);
                if (mp != null) mp.setVolume(mvol, mvol);
            }
        } catch (Throwable t) {
            musicFailed(t.toString());
        }
    }

    private void stopMusic() {
        MediaPlayer m = mp;
        mp = null;
        if (m != null) {
            try { m.stop(); } catch (Throwable t) { /* nada */ }
            try { m.release(); } catch (Throwable t) { /* nada */ }
        }
    }

    /** Avisa una sola vez en pantalla (para poder decirmelo) y sigue sin musica. */
    private void musicFailed(final String why) {
        if (failedShown) return;
        failedShown = true;
        ui.post(new Runnable() {
            @Override public void run() {
                try {
                    Toast.makeText(ctx, "No se pudo tocar la musica en este movil: " + why, Toast.LENGTH_LONG).show();
                } catch (Throwable t) { /* nada */ }
            }
        });
    }

    /** La app pasa a segundo plano (true) o vuelve (false): se calla y se reanuda todo. */
    public void pause(final boolean p) {
        AudioTrack t = track;
        if (t != null) {
            try { if (p) t.pause(); else t.play(); } catch (Throwable e) { /* nada */ }
        }
        if (mh == null) return;
        mh.post(new Runnable() {
            @Override public void run() {
                appPaused = p;
                try {
                    if (mp != null) {
                        if (p) { if (mp.isPlaying()) mp.pause(); }
                        else if (!gamePaused && !mp.isPlaying()) mp.start();
                    }
                } catch (Throwable t) { /* nada */ }
            }
        });
    }

    /** La app se cierra. */
    public void stop() {
        stop = true;
        if (mh != null) {
            mh.post(new Runnable() {
                @Override public void run() { stopMusic(); }
            });
        }
        AudioTrack t = track;
        if (t != null) {
            try { t.pause(); t.flush(); } catch (Throwable e) { /* nada */ }
        }
    }
}
