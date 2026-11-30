/* srb2_jni.c - frontend de Android para el motor de SRB2.
 *
 * Java llama aqui (Native.java); el motor corre en su propio hilo y entrega cada fotograma
 * con port_present(). Java lo recoge con Native.frame() y lo dibuja en una SurfaceView.
 * Las teclas del movil (joystick virtual y botones) entran con Native.key(). */
#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <signal.h>

#include "port.h"
#include "keys.h"

#define FW 320
#define FH 200
#define LOGTAG "SRB2"

enum { ST_IDLE = 0, ST_RUNNING = 1, ST_QUIT = 2, ST_ERROR = 3 };

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static uint32_t front[FW * FH];
static volatile unsigned frame_id, taken_id;
static volatile int state = ST_IDLE;
static volatile int paused;
static uint32_t paused_total_ms, pause_started_ms;
static char errmsg[700];
static char logpath[600];
static int started;
static pthread_t eng_thread;
static volatile int eng_thread_set;

static uint32_t real_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint32_t)ts.tv_sec * 1000u + (uint32_t)ts.tv_nsec / 1000000u);
}

/* ---- funciones que exige el motor (port.h) ---- */

uint32_t port_ms(void)
{
    if (paused) return pause_started_ms - paused_total_ms;   /* el reloj del juego se congela en pausa */
    return real_ms() - paused_total_ms;
}

void port_log(const char *line)
{
    __android_log_print(ANDROID_LOG_INFO, LOGTAG, "%s", line);
}

void port_fatal(const char *msg)
{
    pthread_mutex_lock(&mu);
    snprintf(errmsg, sizeof errmsg, "%s", msg);
    state = ST_ERROR;
    pthread_mutex_unlock(&mu);
    __android_log_print(ANDROID_LOG_ERROR, LOGTAG, "FATAL: %s", msg);
    for (;;) sleep(3600);                 /* Java muestra el error; el hilo se queda parado */
}

void port_exit(int code)
{
    (void)code;
    state = ST_QUIT;
    for (;;) sleep(3600);
}

void port_present(const uint8_t *fb, int w, int h, const uint32_t *pal)
{
    int i, n = w * h;
    if (n > FW * FH) n = FW * FH;
    pthread_mutex_lock(&mu);
    for (i = 0; i < n; i++) front[i] = pal[fb[i]];
    frame_id++;
    pthread_mutex_unlock(&mu);
#ifdef SRB2_CRASHTEST
    if (frame_id == 60) *(volatile int *)0 = 1;   /* solo para probar el aviso de caida */
#endif
    while (paused && state == ST_RUNNING) usleep(20000);
}

/* ---- hilo del motor ---- */

static int   eng_argc;
static char *eng_argv[40];

/* Si el motor se cae (SIGSEGV, etc.) el telefono cerraria la app sin decir nada. Aqui se apunta el
 * fallo para que Java lo ensene en pantalla y el hilo del motor se queda parado. Los fallos de otros
 * hilos (la maquina virtual de Android) se pasan al manejador que ya habia. */
static const int crash_sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT };
static struct sigaction old_act[32];

static const char *sig_name(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS:  return "SIGBUS";
    case SIGFPE:  return "SIGFPE";
    case SIGILL:  return "SIGILL";
    case SIGABRT: return "SIGABRT";
    default:      return "senal";
    }
}

static void crash_handler(int sig, siginfo_t *si, void *ctx)
{
    if (eng_thread_set && pthread_equal(pthread_self(), eng_thread)) {
        snprintf(errmsg, sizeof errmsg, "El motor se ha caido: %s en la direccion %p.\n"
                 "Abajo esta el registro: la ultima linea dice por donde iba.",
                 sig_name(sig), si ? si->si_addr : NULL);
        state = ST_ERROR;
        for (;;) sleep(3600);
    }
    if (sig >= 0 && sig < 32) {
        struct sigaction *o = &old_act[sig];
        if (o->sa_flags & SA_SIGINFO) {
            if (o->sa_sigaction) { o->sa_sigaction(sig, si, ctx); return; }
        } else if (o->sa_handler != SIG_DFL && o->sa_handler != SIG_IGN) {
            o->sa_handler(sig);
            return;
        }
    }
    signal(sig, SIG_DFL);   /* sin manejador previo: al repetirse el fallo, el sistema cierra la app como siempre */
}

static void install_crash_handlers(void)
{
    struct sigaction sa;
    size_t i;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof crash_sigs / sizeof crash_sigs[0]; i++)
        sigaction(crash_sigs[i], &sa, &old_act[crash_sigs[i]]);
}

static void *engine_main(void *arg)
{
    (void)arg;
    eng_thread = pthread_self();
    eng_thread_set = 1;
    state = ST_RUNNING;
    port_run(eng_argc, eng_argv);
    if (state == ST_RUNNING) state = ST_QUIT;
    return NULL;
}

/* ---- JNI ---- */

JNIEXPORT jint JNICALL
Java_com_shute_sonic64_Native_start(JNIEnv *env, jclass cls, jstring jdir, jstring jargs)
{
    const char *dir, *args;
    char *copy, *tok;
    pthread_t th;
    pthread_attr_t at;
    int fd;
    (void)cls;

    if (started) return 0;
    started = 1;

    dir = (*env)->GetStringUTFChars(env, jdir, NULL);
    args = (*env)->GetStringUTFChars(env, jargs, NULL);

    if (chdir(dir) != 0) __android_log_print(ANDROID_LOG_ERROR, LOGTAG, "chdir(%s) fallo", dir);
    setenv("HOME", dir, 1);               /* Android no define HOME; el motor guarda ahi su configuracion */

    /* todo lo que el motor escriba por pantalla/consola va a un archivo (para poder ver errores) */
    snprintf(logpath, sizeof logpath, "%s/srb2_log.txt", dir);
    fd = open(logpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    eng_argc = 0;
    eng_argv[eng_argc++] = strdup("srb2");
    copy = strdup(args);
    for (tok = strtok(copy, " "); tok && eng_argc < 38; tok = strtok(NULL, " "))
        eng_argv[eng_argc++] = strdup(tok);
    eng_argv[eng_argc] = NULL;
    free(copy);

    (*env)->ReleaseStringUTFChars(env, jdir, dir);
    (*env)->ReleaseStringUTFChars(env, jargs, args);

    install_crash_handlers();
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 8u * 1024u * 1024u);   /* el motor usa bastante pila */
    if (pthread_create(&th, &at, engine_main, NULL) != 0) {
        snprintf(errmsg, sizeof errmsg, "No se pudo crear el hilo del motor");
        state = ST_ERROR;
        return -1;
    }
    pthread_detach(th);
    return 0;
}

/* Copia el ultimo fotograma (320x200, ARGB) a out. Devuelve false si no hay uno nuevo. */
JNIEXPORT jboolean JNICALL
Java_com_shute_sonic64_Native_frame(JNIEnv *env, jclass cls, jintArray out)
{
    (void)cls;
    if (frame_id == taken_id) return JNI_FALSE;
    pthread_mutex_lock(&mu);
    (*env)->SetIntArrayRegion(env, out, 0, FW * FH, (const jint *)front);
    taken_id = frame_id;
    pthread_mutex_unlock(&mu);
    return JNI_TRUE;
}

/* Codigos logicos de Java -> teclas del motor (controles por defecto de SRB2 Demo 4). */
JNIEXPORT void JNICALL
Java_com_shute_sonic64_Native_key(JNIEnv *env, jclass cls, jboolean down, jint code)
{
    int k = 0;
    (void)env; (void)cls;
    switch (code) {
    case 0:  k = KEY_UPARROW;    break;
    case 1:  k = KEY_DOWNARROW;  break;
    case 2:  k = KEY_LEFTARROW;  break;
    case 3:  k = KEY_RIGHTARROW; break;
    case 4:  k = '/';            break;   /* saltar */
    case 5:  k = '.';            break;   /* girar / rodar */
    case 6:  k = KEY_CTRL;       break;   /* lanzar anillo */
    case 7:  k = KEY_ENTER;      break;
    case 8:  k = KEY_ESCAPE;     break;
    case 9:  k = ',';            break;   /* desplazarse a la izquierda */
    case 10: k = KEY_SPACE;      break;   /* desplazarse a la derecha */
    case 11: k = 'y';            break;
    case 12: k = 'n';            break;
    default: break;
    }
    if (k) port_key(down ? 1 : 0, k);
}

JNIEXPORT jint JNICALL
Java_com_shute_sonic64_Native_state(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    return state;
}

JNIEXPORT void JNICALL
Java_com_shute_sonic64_Native_pause(JNIEnv *env, jclass cls, jboolean p)
{
    (void)env; (void)cls;
    if (p && !paused) {
        pause_started_ms = real_ms();
        paused = 1;
    } else if (!p && paused) {
        paused_total_ms += real_ms() - pause_started_ms;
        paused = 0;
    }
}

/* Efectos de sonido ya mezclados por el motor (platform/snd_mixer.c): PCM de 16 bits, estereo, PORT_AUDIO_RATE.
 * Lo llama el hilo de audio de Java (Audio.java) una y otra vez; el AudioTrack frena el ritmo. */
JNIEXPORT jint JNICALL
Java_com_shute_sonic64_Native_audio(JNIEnv *env, jclass cls, jshortArray out, jint frames)
{
    static short tmp[2 * 4096];      /* solo lo toca el hilo de audio */
    jsize len;
    (void)cls;
    if (!out || frames <= 0) return 0;
    if (frames > 4096) frames = 4096;
    len = (*env)->GetArrayLength(env, out);
    if (len / 2 < frames) frames = len / 2;
    if (frames <= 0) return 0;
    port_audio_mix(tmp, frames);
    (*env)->SetShortArrayRegion(env, out, 0, frames * 2, tmp);
    return frames;
}

/* Siguiente orden de musica del motor ("P 3 1", "S", "A", "R", "V 15") o null si no hay ninguna. */
JNIEXPORT jstring JNICALL
Java_com_shute_sonic64_Native_music(JNIEnv *env, jclass cls)
{
    char cmd[64];
    (void)cls;
    if (!port_music_poll(cmd, sizeof cmd)) return NULL;
    return (*env)->NewStringUTF(env, cmd);
}

static void clean_text(char *s)
{
    for (; *s; s++)
        if (((unsigned char)*s < 32 && *s != '\n') || (unsigned char)*s >= 127) *s = '?';
}

/* Mensaje del error fatal del motor (texto simple, sin caracteres raros). */
JNIEXPORT jstring JNICALL
Java_com_shute_sonic64_Native_error(JNIEnv *env, jclass cls)
{
    char tmp[sizeof errmsg];
    (void)cls;
    pthread_mutex_lock(&mu);
    memcpy(tmp, errmsg, sizeof tmp);
    pthread_mutex_unlock(&mu);
    tmp[sizeof tmp - 1] = 0;
    clean_text(tmp);
    return (*env)->NewStringUTF(env, tmp);
}

/* Final del registro del motor (lo que habria salido por la consola). */
JNIEXPORT jstring JNICALL
Java_com_shute_sonic64_Native_log(JNIEnv *env, jclass cls)
{
    char buf[1800];
    size_t n = 0;
    FILE *f;
    long len;
    (void)cls;
    buf[0] = 0;
    f = fopen(logpath, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        len = ftell(f);
        if (len > (long)sizeof(buf) - 1) len = (long)sizeof(buf) - 1;
        fseek(f, -len, SEEK_END);
        n = fread(buf, 1, (size_t)len, f);
        fclose(f);
    }
    buf[n] = 0;
    clean_text(buf);
    return (*env)->NewStringUTF(env, buf);
}
