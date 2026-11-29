package com.shute.sonic64;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

/** Pantalla del juego: dibuja el fotograma de SRB2 (320x200) y los controles tactiles. */
public class GameView extends SurfaceView implements SurfaceHolder.Callback, Runnable {
    static final int W = 320, H = 200;
    // codigos logicos de tecla (los traduce srb2_jni.c a las teclas del motor)
    static final int K_UP = 0, K_DOWN = 1, K_LEFT = 2, K_RIGHT = 3, K_JUMP = 4, K_SPIN = 5,
            K_FIRE = 6, K_ENTER = 7, K_ESC = 8, K_YES = 11, K_NO = 12;
    static final long MIN_HOLD_MS = 70;   // un toque rapido dura al menos 2 pasos del motor

    volatile boolean stop = false;
    volatile boolean dirty = true;
    volatile Thread th;
    final MainActivity act;
    final float dp;
    SurfaceHolder sh;

    final int[] px = new int[W * H];
    final Bitmap bmp = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
    boolean gotFrame = false;
    String errText = null;

    final Paint paint = new Paint();   // dibujo del fotograma (sin suavizado: pixeles nitidos)
    final Paint txt = new Paint();
    final Paint mono = new Paint();
    final Paint lab = new Paint();
    final Paint fill = new Paint();
    final Paint line = new Paint();
    final RectF dst = new RectF();

    // teclas pulsadas ahora mismo
    final boolean[] held = new boolean[16];
    final boolean[] relPending = new boolean[16];
    final long[] downAt = new long[16];

    static class Btn {
        final RectF r = new RectF();
        final String label;
        final int code;
        final boolean round;
        int pid = -1;
        Btn(String l, int c, boolean rd) { label = l; code = c; round = rd; }
    }
    final Btn jump = new Btn("SALTO", K_JUMP, true);
    final Btn spin = new Btn("GIRO", K_SPIN, true);
    final Btn fire = new Btn("ANILLO", K_FIRE, true);
    final Btn menu = new Btn("MENU", K_ESC, false);
    final Btn ok = new Btn("OK", K_ENTER, false);
    final Btn yes = new Btn("Y", K_YES, false);
    final Btn no = new Btn("N", K_NO, false);
    final Btn[] btns = { jump, spin, fire, menu, ok, yes, no };

    // joystick flotante (mitad izquierda de la pantalla)
    int joyId = -1;
    float joyX0, joyY0, joyX, joyY, joyR, hintX, hintY;

    public GameView(Context c) {
        super(c);
        act = (MainActivity) c;
        dp = c.getResources().getDisplayMetrics().density;
        getHolder().addCallback(this);
        paint.setFilterBitmap(false);
        txt.setAntiAlias(true);
        txt.setColor(Color.WHITE);
        txt.setTypeface(Typeface.DEFAULT_BOLD);
        mono.setAntiAlias(true);
        mono.setTypeface(Typeface.MONOSPACE);
        lab.setAntiAlias(true);
        lab.setTypeface(Typeface.DEFAULT_BOLD);
        lab.setTextAlign(Paint.Align.CENTER);
        fill.setAntiAlias(true);
        line.setAntiAlias(true);
        line.setStyle(Paint.Style.STROKE);
        joyR = 52 * dp;
    }

    // ------------------------------------------------------------ disposicion

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        layout(w, h);
    }

    void setCircle(Btn b, float cx, float cy, float rad) {
        b.r.set(cx - rad, cy - rad, cx + rad, cy + rad);
    }

    void layout(int cw, int ch) {
        float R = Math.min(ch * 0.13f, 70 * dp);
        setCircle(jump, cw - R * 1.9f, ch - R * 1.9f, R * 1.15f);
        setCircle(spin, cw - R * 4.3f, ch - R * 1.2f, R * 0.9f);
        setCircle(fire, cw - R * 3.4f, ch - R * 3.5f, R * 0.7f);
        float m = R * 0.25f, bh = R * 0.75f, x = cw - m;
        Btn[] top = { menu, ok, yes, no };
        float[] ww = { R * 1.6f, R * 1.1f, R * 0.8f, R * 0.8f };
        for (int i = 0; i < top.length; i++) {
            top[i].r.set(x - ww[i], m, x, m + bh);
            x -= ww[i] + m;
        }
        hintX = joyR * 1.8f;
        hintY = ch - joyR * 1.8f;
        dirty = true;
    }

    // ------------------------------------------------------------ teclas

    void setKey(final int code, boolean down) {
        if (down) {
            relPending[code] = false;
            if (!held[code]) {
                held[code] = true;
                downAt[code] = System.currentTimeMillis();
                Native.key(true, code);
            }
        } else if (held[code]) {
            long dt = System.currentTimeMillis() - downAt[code];
            if (dt >= MIN_HOLD_MS) {
                held[code] = false;
                Native.key(false, code);
            } else {
                relPending[code] = true;
                postDelayed(new Runnable() {
                    @Override public void run() {
                        if (relPending[code]) {
                            relPending[code] = false;
                            if (held[code]) {
                                held[code] = false;
                                Native.key(false, code);
                            }
                        }
                    }
                }, MIN_HOLD_MS - dt);
            }
        }
    }

    void releaseAll() {
        for (int k = 0; k < held.length; k++) {
            relPending[k] = false;
            if (held[k]) {
                held[k] = false;
                Native.key(false, k);
            }
        }
        joyId = -1;
        for (Btn b : btns) b.pid = -1;
        dirty = true;
    }

    void updateJoy() {
        float dx = joyX - joyX0, dy = joyY - joyY0;
        float l = (float) Math.hypot(dx, dy);
        if (l > joyR) {   // el joystick sigue al dedo
            joyX0 = joyX - dx * joyR / l;
            joyY0 = joyY - dy * joyR / l;
            dx = joyX - joyX0;
            dy = joyY - joyY0;
        }
        float th2 = joyR * 0.4f;
        setKey(K_UP, dy < -th2);
        setKey(K_DOWN, dy > th2);
        setKey(K_LEFT, dx < -th2);
        setKey(K_RIGHT, dx > th2);
    }

    void releasePointer(int id) {
        if (id == joyId) {
            joyId = -1;
            setKey(K_UP, false);
            setKey(K_DOWN, false);
            setKey(K_LEFT, false);
            setKey(K_RIGHT, false);
        }
        for (Btn b : btns) {
            if (b.pid == id) {
                b.pid = -1;
                setKey(b.code, false);
            }
        }
    }

    Btn hit(float x, float y) {
        float pad = 6 * dp;
        for (Btn b : btns) {
            if (x >= b.r.left - pad && x <= b.r.right + pad && y >= b.r.top - pad && y <= b.r.bottom + pad) return b;
        }
        return null;
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int a = e.getActionMasked();
        int idx = e.getActionIndex();
        if (Native.state() == 3) {   // pantalla de error: tocar cierra
            if (a == MotionEvent.ACTION_UP) act.finish();
            return true;
        }
        if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) {
            int id = e.getPointerId(idx);
            float x = e.getX(idx), y = e.getY(idx);
            Btn b = hit(x, y);
            if (b != null) {
                b.pid = id;
                setKey(b.code, true);
            } else if (x < getWidth() * 0.5f && joyId < 0) {
                joyId = id;
                joyX0 = x;
                joyY0 = y;
                joyX = x;
                joyY = y;
                updateJoy();
            }
        } else if (a == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                if (e.getPointerId(i) == joyId) {
                    joyX = e.getX(i);
                    joyY = e.getY(i);
                    updateJoy();
                }
            }
        } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_POINTER_UP) {
            releasePointer(e.getPointerId(idx));
        } else if (a == MotionEvent.ACTION_CANCEL) {
            releaseAll();
        }
        dirty = true;
        return true;
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (!hasFocus) releaseAll();
    }

    // ------------------------------------------------------------ hilo de dibujo

    @Override public void surfaceCreated(SurfaceHolder h) {
        sh = h;
        Thread t = new Thread(this, "srb2-ui");
        th = t;
        t.start();
    }

    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
        dirty = true;
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        Thread t = th;
        th = null;
        if (t != null) {
            try { t.join(500); } catch (Throwable x) { }
        }
        releaseAll();
    }

    @Override public void run() {
        Thread me = Thread.currentThread();
        long lastDraw = 0;
        while (th == me && !stop) {
            boolean nf = Native.frame(px);
            if (nf) {
                bmp.setPixels(px, 0, W, 0, 0, W, H);
                gotFrame = true;
            }
            int st = Native.state();
            if (st == 2) {   // el juego se cerro solo (Salir del menu)
                act.runOnUiThread(new Runnable() {
                    @Override public void run() { act.finish(); }
                });
                return;
            }
            long now = System.currentTimeMillis();
            if (nf || dirty || now - lastDraw > 250) {
                dirty = false;
                lastDraw = now;
                Canvas c = null;
                try {
                    c = sh.lockCanvas();
                    if (c != null) draw(c, st);
                } catch (Throwable t) {
                    // no pasa nada: se reintenta en el siguiente fotograma
                } finally {
                    if (c != null) {
                        try { sh.unlockCanvasAndPost(c); } catch (Throwable t) { }
                    }
                }
            }
            try { Thread.sleep(4); } catch (Throwable t) { }
        }
    }

    void draw(Canvas c, int st) {
        int cw = c.getWidth(), ch = c.getHeight();
        c.drawColor(Color.BLACK);
        if (st == 3) {
            drawError(c, cw, ch);
            return;
        }
        float sc = Math.min(cw / 4f, ch / 3f);   // pantalla 4:3, como en los monitores de la epoca
        float vw = sc * 4f, vh = sc * 3f, ox = (cw - vw) / 2f, oy = (ch - vh) / 2f;
        if (gotFrame) {
            dst.set(ox, oy, ox + vw, oy + vh);
            c.drawBitmap(bmp, null, dst, paint);
        } else {
            txt.setColor(Color.WHITE);
            txt.setTextAlign(Paint.Align.CENTER);
            txt.setTextSize(ch * 0.06f);
            c.drawText("Cargando SRB2...", cw / 2f, ch / 2f, txt);
        }
        drawControls(c);
    }

    void drawControls(Canvas c) {
        fill.setStyle(Paint.Style.FILL);
        if (joyId >= 0) {
            fill.setColor(0x33FFFFFF);
            c.drawCircle(joyX0, joyY0, joyR, fill);
            fill.setColor(0x88FFFFFF);
            c.drawCircle(joyX, joyY, joyR * 0.45f, fill);
        } else {
            line.setColor(0x44FFFFFF);
            line.setStrokeWidth(2 * dp);
            c.drawCircle(hintX, hintY, joyR, line);
        }
        for (Btn b : btns) {
            fill.setColor(b.pid >= 0 ? 0x99FFFFFF : 0x44FFFFFF);
            if (b.round) c.drawOval(b.r, fill);
            else c.drawRoundRect(b.r, 12 * dp, 12 * dp, fill);
            float ts = b.round ? Math.min(b.r.width(), b.r.height()) * 0.22f : b.r.height() * 0.5f;
            lab.setTextSize(ts);
            lab.setColor(0xDDFFFFFF);
            c.drawText(b.label, b.r.centerX(), b.r.centerY() + ts * 0.35f, lab);
        }
    }

    // ------------------------------------------------------------ pantalla de error

    static String tail(String s, int n) {
        if (s == null) return "";
        String[] l = s.split("\n");
        StringBuilder sb = new StringBuilder();
        for (int i = Math.max(0, l.length - n); i < l.length; i++) sb.append(l[i]).append('\n');
        return sb.toString();
    }

    float wrap(Canvas c, String s, float x, float y, float maxW, Paint p, int color) {
        p.setColor(color);
        float lh = p.getTextSize() * 1.25f;
        String[] paras = s.split("\n");
        for (int k = 0; k < paras.length; k++) {
            String para = paras[k];
            if (para.length() == 0) {
                y += lh;
                continue;
            }
            int i = 0;
            while (i < para.length()) {
                int n = p.breakText(para, i, para.length(), true, maxW, null);
                if (n <= 0) n = 1;
                y += lh;
                c.drawText(para, i, i + n, x, y, p);
                i += n;
            }
        }
        return y;
    }

    void drawError(Canvas c, int cw, int ch) {
        if (errText == null) {
            String e = Native.error();
            String lg = Native.log();
            errText = (e == null ? "" : e) + "\n\n--- registro ---\n" + tail(lg, 14);
        }
        c.drawColor(0xFF200000);
        float m = 16 * dp;
        txt.setColor(Color.WHITE);
        txt.setTextAlign(Paint.Align.LEFT);
        txt.setTextSize(20 * dp);
        c.drawText("SRB2 se ha parado (error)", m, m + 20 * dp, txt);
        mono.setTextSize(12 * dp);
        wrap(c, errText, m, m + 30 * dp, cw - 2 * m, mono, 0xFFFFE0E0);
        txt.setTextSize(15 * dp);
        c.drawText("Toca la pantalla para cerrar. Hazle una captura y mandamela.", m, ch - m, txt);
    }
}
