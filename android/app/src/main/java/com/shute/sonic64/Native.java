package com.shute.sonic64;

/** Puente con el motor de SRB2 (app/src/main/cpp/srb2_jni.c). */
public class Native {
    static { System.loadLibrary("srb2"); }

    /** Arranca el motor en su propio hilo. dir = carpeta de datos (con srb2.srb), args = parametros del motor. */
    public static native int start(String dir, String args);
    /** Copia el ultimo fotograma (320x200 ARGB) a out; false si no hay uno nuevo. */
    public static native boolean frame(int[] out);
    /** Tecla logica: 0 arriba, 1 abajo, 2 izq, 3 der, 4 salto, 5 giro, 6 anillo, 7 enter, 8 esc, 9/10 desplazarse izq/der, 11 Y, 12 N. */
    public static native void key(boolean down, int code);
    /** 0 sin arrancar, 1 jugando, 2 salio, 3 error. */
    public static native int state();
    public static native void pause(boolean p);
    /** Pide al motor "frames" fotogramas de efectos ya mezclados (16 bits, estereo, 44100 Hz) y los deja en out. */
    public static native int audio(short[] out, int frames);
    /** Siguiente orden de musica del motor ("P 3 1" tocar music_3.mid en bucle, "S", "A", "R", "V 15") o null. */
    public static native String music();
    public static native String error();
    public static native String log();
}
