package com.shute.sonic64;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

public class MainActivity extends Activity {
    static final int REQ_PICK = 1;
    /** Parametros del motor: directo al nivel 1 (con sonido y musica). */
    static final String GAME_ARGS = "-warp 1 -skill 1";

    File dataFile;
    GameView gv;
    Audio audio;
    boolean gameStarted;
    TextView info;
    Button pick;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        hideBars();
        dataFile = new File(getFilesDir(), "srb2.srb");
        if (validWad(dataFile)) startGame(); else showPicker("");
    }

    void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    /** Un WAD de SRB2: empieza por PWAD/IWAD y pesa mas de 1 MB. */
    static boolean validWad(File f) {
        if (!f.exists() || f.length() < 1000000L) return false;
        try {
            FileInputStream in = new FileInputStream(f);
            byte[] h = new byte[4];
            int n = in.read(h);
            in.close();
            if (n != 4) return false;
            String s = new String(h, "US-ASCII");
            return s.equals("PWAD") || s.equals("IWAD");
        } catch (Throwable t) {
            return false;
        }
    }

    void showPicker(String msg) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setBackgroundColor(Color.BLACK);
        box.setPadding(48, 24, 48, 24);

        info = new TextView(this);
        info.setTextColor(Color.WHITE);
        info.setTextSize(17);
        info.setGravity(Gravity.CENTER);
        String text = "SRB2 para Android\n\n"
                + "Para jugar necesito el archivo de datos del juego: Srb2.srb\n"
                + "(el de la Demo 4 de la web oficial de SRB2).\n"
                + "Pulsa el boton y buscalo, suele estar en Descargas.";
        if (msg.length() > 0) text += "\n\n" + msg;
        info.setText(text);
        box.addView(info);

        pick = new Button(this);
        pick.setText("ELEGIR Srb2.srb");
        pick.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                startActivityForResult(i, REQ_PICK);
            }
        });
        box.addView(pick);
        setContentView(box);
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        info.setText("Copiando el archivo (16 MB)... espera unos segundos");
        pick.setEnabled(false);
        new Thread(new Runnable() {
            @Override public void run() {
                String err = null;
                File tmp = new File(getFilesDir(), "srb2.srb.tmp");
                try {
                    InputStream in = getContentResolver().openInputStream(uri);
                    OutputStream out = new FileOutputStream(tmp);
                    byte[] buf = new byte[1 << 16];
                    int n;
                    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                    out.close();
                    in.close();
                    if (!validWad(tmp)) err = "Ese archivo no parece el Srb2.srb (no es un WAD valido). Prueba con otro.";
                    else if (!tmp.renameTo(dataFile)) err = "No se pudo guardar el archivo.";
                } catch (Throwable t) {
                    err = "Error al copiar: " + t;
                }
                if (err != null) tmp.delete();
                final String fe = err;
                runOnUiThread(new Runnable() {
                    @Override public void run() {
                        if (fe == null) startGame(); else showPicker(fe);
                    }
                });
            }
        }).start();
    }

    void startGame() {
        try {
            Native.start(getFilesDir().getAbsolutePath(), GAME_ARGS);
        } catch (Throwable t) {   // por ejemplo, la libreria del motor no se pudo cargar en este movil
            gameStarted = false;
            showMessage("No se pudo cargar el motor del juego:\n\n" + t
                    + "\n\nHaz una captura de esta pantalla y mandamela.");
            return;
        }
        gameStarted = true;
        audio = new Audio(this, getFilesDir());
        audio.start();
        gv = new GameView(this);
        setContentView(gv);
    }

    void showMessage(String msg) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setBackgroundColor(0xFF200000);
        box.setPadding(48, 24, 48, 24);
        TextView tv = new TextView(this);
        tv.setTextColor(Color.WHITE);
        tv.setTextSize(15);
        tv.setText(msg);
        box.addView(tv);
        setContentView(box);
    }

    @Override protected void onPause() {
        super.onPause();
        if (gameStarted) Native.pause(true);
        if (audio != null) audio.pause(true);
    }

    @Override protected void onResume() {
        super.onResume();
        hideBars();
        if (gameStarted) Native.pause(false);
        if (audio != null) audio.pause(false);
    }

    /** El boton Atras abre/cierra el menu del juego (como la tecla Esc). */
    @Override public void onBackPressed() {
        if (gameStarted) {
            Native.key(true, 8);
            Native.key(false, 8);
        } else {
            super.onBackPressed();
        }
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        if (gv != null) gv.stop = true;
        if (audio != null) audio.stop();
        // el motor corre en un hilo nativo que no sabe terminar solo: cerramos el proceso entero
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }
}
