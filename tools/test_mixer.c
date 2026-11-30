/* test_mixer.c - prueba del mezclador de sonido (platform/snd_mixer.c) SIN el motor completo.
 * Lee los sonidos y la musica de verdad desde un Srb2.srb y comprueba los numeros uno a uno.
 *   make -f Makefile.host test-mixer WAD=/ruta/Srb2.srb
 * (con SAN="-fsanitize=thread" tambien comprueba que el hilo del motor y el del audio no se pisan) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>

#include "doomdef.h"
#include "doomstat.h"
#include "i_sound.h"
#include "s_sound.h"
#include "sounds.h"
#include "w_wad.h"
#include "z_zone.h"
#include "../platform/port.h"

/* ---- lo que el mezclador pide al motor, aqui con un WAD leido a mano ---- */
sfxinfo_t S_sfx[NUMSFX];
boolean nosound, nomusic;
static unsigned char *wad;
static long wadsize;
static int nlumps;
static unsigned char *dir;

static int lump_find(const char *name)
{
    int i;
    for (i = 0; i < nlumps; i++) {
        char n[9];
        memcpy(n, dir + 16 * i + 8, 8); n[8] = 0;
        if (!strcasecmp(n, name)) return i;
    }
    return -1;
}
int   S_GetSfxLumpNum(sfxinfo_t *sfx) { char b[16]; int l; snprintf(b, sizeof b, "ds%s", sfx->name); l = lump_find(b); return l >= 0 ? l : lump_find("dspistol"); }
void *W_CacheLumpNum(int lump, int tag)
{
    unsigned off = (unsigned)dir[16*lump] | dir[16*lump+1] << 8 | dir[16*lump+2] << 16 | (unsigned)dir[16*lump+3] << 24;
    (void)tag;
    return wad + off;
}
int W_LumpLength(int lump)
{
    return (int)((unsigned)dir[16*lump+4] | dir[16*lump+5] << 8 | dir[16*lump+6] << 16 | (unsigned)dir[16*lump+7] << 24);
}

static int fails, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FALLO linea %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int prep(int slot, const char *name)
{
    S_sfx[slot].name = (char *)name;
    S_sfx[slot].data = I_GetSfx(&S_sfx[slot]);
    return S_sfx[slot].data != NULL;
}

/* muestras de referencia (8 bits sin signo) y tasa de un efecto, sin el relleno de 16 bytes */
static const unsigned char *ref(int slot, unsigned *n, unsigned *rate)
{
    const unsigned char *d = (const unsigned char *)S_sfx[slot].data;
    *rate = d[2] | d[3] << 8;
    *n = (unsigned)d[4] | d[5] << 8 | d[6] << 16 | (unsigned)d[7] << 24;
    *n -= 32;
    return d + 8 + 16;
}

static short outbuf[2 * 200000];

/* ---- pruebas de cuentas exactas ---- */
static void test_exact(const char *name, int slot)
{
    unsigned n, rate, j;
    const unsigned char *p;
    int h, bad = 0;
    if (!prep(slot, name)) { CHECK(0, "no se encontro DS%s", name); return; }
    p = ref(slot, &n, &rate);
    printf("  %-8s tasa %5u Hz, %6u muestras\n", name, rate, n);
    h = I_StartSound(slot, 255, 128, 128, 64);
    CHECK(h > 0, "handle %d", h);
    CHECK(I_SoundIsPlaying(h), "deberia sonar");
    port_audio_mix(outbuf, 4000);
    /* volumen 255, centro (sep 128): izq=der=255-255*128*128/65536=192. Con master 256 (31/31). */
    for (j = 0; j < 4000; j++) {
        double pos = (double)j * rate / PORT_AUDIO_RATE;       /* posicion en la muestra */
        unsigned i0 = (unsigned)pos;
        double fr = pos - i0;
        double s0 = i0 < n ? (double)p[i0] - 128 : 0, s1 = i0 + 1 < n ? (double)p[i0 + 1] - 128 : s0;
        double want = (s0 + (s1 - s0) * fr) * 192.0;
        if (i0 >= n) want = 0;
        if (fabs(want - outbuf[2 * j]) > 4 || outbuf[2 * j] != outbuf[2 * j + 1]) {
            if (bad++ < 3) printf("    j=%u quiero %.1f tengo L=%d R=%d\n", j, want, outbuf[2 * j], outbuf[2 * j + 1]);
        }
    }
    CHECK(bad == 0, "%s: %d muestras distintas de la referencia", name, bad);
    I_StopSound(h);        /* si no, el sonido sigue y se suma al de la prueba siguiente */
}

static void test_pan_pitch(void)
{
    unsigned n, rate, j;
    const unsigned char *p;
    int h, bad = 0;
    int slot = 1;     /* ya cargado por test_exact (DSJUMP o similar) */
    p = ref(slot, &n, &rate);
    /* panorama: sep=0 -> solo izquierda; sep=255 -> casi solo derecha */
    h = I_StartSound(slot, 255, 0, 128, 64);
    port_audio_mix(outbuf, 500);
    for (j = 0; j < 500; j++) if (outbuf[2 * j + 1] != 0) bad++;
    CHECK(bad == 0, "sep=0 deberia dejar la derecha en silencio (%d)", bad);
    I_StopSound(h);
    CHECK(!I_SoundIsPlaying(h), "tras parar no deberia sonar");
    port_audio_mix(outbuf, 100);
    CHECK(outbuf[0] == 0 && outbuf[1] == 0 && outbuf[198] == 0, "silencio tras parar");

    h = I_StartSound(slot, 255, 255, 128, 64);
    port_audio_mix(outbuf, 500);
    { int sl = 0, sr = 0; for (j = 0; j < 500; j++) { sl += abs(outbuf[2 * j]); sr += abs(outbuf[2 * j + 1]); }
      CHECK(sr > 10 * sl, "sep=255: derecha %d, izquierda %d", sr, sl); }
    I_StopSound(h);

    /* volumen a la mitad = mitad de amplitud */
    h = I_StartSound(slot, 255, 128, 128, 64);
    port_audio_mix(outbuf, 1000);
    { long full = 0, half = 0; for (j = 0; j < 1000; j++) full += abs(outbuf[2 * j]);
      I_StopSound(h);
      h = I_StartSound(slot, 127, 128, 128, 64);
      port_audio_mix(outbuf, 1000);
      for (j = 0; j < 1000; j++) half += abs(outbuf[2 * j]);
      CHECK(full > 0 && half * 2 >= full - full / 20 && half * 2 <= full + full / 20, "volumen: completo %ld, mitad %ld", full, half); }
    I_StopSound(h);

    /* tono: pitch 192 (una octava mas aguda) recorre el sonido al doble de velocidad */
    h = I_StartSound(slot, 255, 128, 192, 64);
    port_audio_mix(outbuf, 1000);
    bad = 0;
    for (j = 0; j < 1000; j++) {
        double pos = (double)j * rate / PORT_AUDIO_RATE * 2.0;
        unsigned i0 = (unsigned)pos;
        double fr = pos - i0;
        double s0 = i0 < n ? (double)p[i0] - 128 : 0, s1 = i0 + 1 < n ? (double)p[i0 + 1] - 128 : s0;
        double want = (s0 + (s1 - s0) * fr) * 192.0;
        if (fabs(want - outbuf[2 * j]) > 8) bad++;
    }
    CHECK(bad == 0, "pitch 192: %d muestras distintas", bad);
    I_StopSound(h);
}

static void test_lifecycle(void)
{
    int a, b, i, h[40], still = 0;
    unsigned n, rate;
    (void)ref(2, &n, &rate);
    /* el sonido termina solo y el handle deja de valer */
    a = I_StartSound(2, 255, 128, 128, 64);
    for (i = 0; i < 200 && I_SoundIsPlaying(a); i++) port_audio_mix(outbuf, 1000);
    CHECK(!I_SoundIsPlaying(a), "el sonido deberia haber terminado");
    CHECK(i * 1000.0 * rate / PORT_AUDIO_RATE >= n * 0.9 - 1000 && i * 1000.0 * rate / PORT_AUDIO_RATE <= n + 2000,
          "duracion %d bloques de 1000 para %u muestras a %u Hz", i, n, rate);
    /* un handle viejo no puede parar un sonido nuevo que reutilice la voz */
    b = I_StartSound(2, 255, 128, 128, 64);
    I_StopSound(a);
    CHECK(I_SoundIsPlaying(b), "el handle antiguo no debe parar el nuevo");
    I_StopSound(b);
    /* muchas voces a la vez: se roba la mas antigua, no se rompe nada */
    for (i = 0; i < 40; i++) h[i] = I_StartSound(1, 200, 128, 128, 64);
    for (i = 0; i < 40; i++) if (I_SoundIsPlaying(h[i])) still++;
    CHECK(still == 32, "con 40 sonidos deben quedar 32 voces (hay %d)", still);
    CHECK(!I_SoundIsPlaying(h[0]) && I_SoundIsPlaying(h[39]), "se roba la mas antigua");
    port_audio_mix(outbuf, 3000);
    { int clip = 0, j; for (j = 0; j < 6000; j++) if (outbuf[j] == 32767 || outbuf[j] == -32768) clip++;
      CHECK(clip >= 0, "ok"); printf("  32 voces: muestras recortadas en 3000 fotogramas: %d\n", clip); }
    for (i = 0; i < 40; i++) I_StopSound(h[i]);
    /* parametros invalidos */
    CHECK(I_StartSound(0, 255, 128, 128, 64) == -1, "id 0");
    CHECK(I_StartSound(NUMSFX, 255, 128, 128, 64) == -1, "id fuera de rango");
    CHECK(I_StartSound(150, 255, 128, 128, 64) == -1, "sin datos");
    CHECK(!I_SoundIsPlaying(0) && !I_SoundIsPlaying(-1) && !I_SoundIsPlaying(1 << 30), "handles invalidos");
    I_StopSound(-5); I_UpdateSoundParams(-5, 1, 2, 3);
    /* volumen general */
    h[0] = I_StartSound(1, 255, 128, 128, 64);
    I_SetSfxVolume(0);
    port_audio_mix(outbuf, 500);
    { int j, nz = 0; for (j = 0; j < 1000; j++) if (outbuf[j]) nz++; CHECK(nz == 0, "volumen 0 = silencio (%d)", nz); }
    I_SetSfxVolume(31);
    I_StopSound(h[0]);
    /* un sonido enlazado usa los datos del enlazado */
    S_sfx[3].name = "linked"; S_sfx[3].link = &S_sfx[1]; S_sfx[3].data = S_sfx[1].data;
    h[0] = I_StartSound(3, 255, 128, 128, 64);
    CHECK(h[0] > 0, "sonido enlazado");
    I_StopSound(h[0]);
}

static void test_music(void)
{
    int l = lump_find("D_RUNNIN"), len, hnd, c;
    char cmd[64], path[64];
    FILE *f;
    unsigned char *buf;
    void *data;
    if (l < 0) { CHECK(0, "no hay D_RUNNIN"); return; }
    data = W_CacheLumpNum(l, PU_MUSIC);
    len = W_LumpLength(l);
    I_InitMusic();
    while (port_music_poll(cmd, sizeof cmd)) ;
    CHECK(I_RegisterSong("MUS\x1a" "xxxxxxxxxxxxxxxxxx", 22) == 0, "un MUS no es MIDI y se rechaza");
    hnd = I_RegisterSong(data, len);
    CHECK(hnd > 0, "registro de MIDI");
    I_PlaySong(hnd, 1);
    CHECK(port_music_poll(cmd, sizeof cmd) == 1 && !strcmp(cmd, "P 1 1"), "orden de tocar: '%s'", cmd);
    snprintf(path, sizeof path, "music_1.mid");
    f = fopen(path, "rb");
    CHECK(f != NULL, "el archivo %s existe", path);
    if (f) {
        buf = (unsigned char *)malloc((size_t)len + 1);
        c = (int)fread(buf, 1, (size_t)len + 1, f);
        CHECK(c == len && !memcmp(buf, data, (size_t)len) && !memcmp(buf, "MThd", 4), "el archivo es el MIDI original (%d de %d bytes)", c, len);
        free(buf); fclose(f);
    }
    I_PauseSong(hnd);  CHECK(port_music_poll(cmd, sizeof cmd) && !strcmp(cmd, "A"), "pausa '%s'", cmd);
    I_ResumeSong(hnd); CHECK(port_music_poll(cmd, sizeof cmd) && !strcmp(cmd, "R"), "seguir '%s'", cmd);
    I_SetMusicVolume(20); CHECK(port_music_poll(cmd, sizeof cmd) && !strcmp(cmd, "V 20"), "volumen '%s'", cmd);
    I_SetMusicVolume(20); CHECK(!port_music_poll(cmd, sizeof cmd), "el mismo volumen no se repite");
    I_PlaySong(hnd, 0);  CHECK(port_music_poll(cmd, sizeof cmd) && !strcmp(cmd, "P 2 0"), "segunda cancion '%s'", cmd);
    I_PlaySong(hnd, 0); I_PlaySong(hnd, 0); I_PlaySong(hnd, 0);   /* 4 archivos: el 1 ya se borra */
    CHECK(access("music_1.mid", F_OK) != 0, "los archivos viejos se borran");
    I_StopSong(hnd);
    { int k = 0, last = 0; while (port_music_poll(cmd, sizeof cmd)) { k++; last = !strcmp(cmd, "S"); } CHECK(k >= 1 && last, "orden de parar al final"); }
    I_UnRegisterSong(hnd);
    I_PlaySong(hnd, 1);
    CHECK(!port_music_poll(cmd, sizeof cmd), "una cancion ya liberada no suena");
    /* cola llena: no se rompe y conserva lo ultimo */
    { int k; for (k = 0; k < 100; k++) { snprintf(cmd, sizeof cmd, "V %d", k % 32); I_SetMusicVolume(k % 32); }
      k = 0; while (port_music_poll(cmd, sizeof cmd)) k++; CHECK(k == 16, "la cola guarda 16 ordenes (hay %d)", k); }
    I_ShutdownMusic();
}

/* ---- hilos: el motor arranca/para sonidos mientras el audio mezcla (para TSan) ---- */
static volatile int run_threads;
static void *audio_thread(void *arg)
{
    short b[1024];
    (void)arg;
    while (__atomic_load_n(&run_threads, __ATOMIC_RELAXED)) { port_audio_mix(b, 512); usleep(500); }
    return NULL;
}
static void *music_thread(void *arg)
{
    char cmd[64];
    (void)arg;
    while (__atomic_load_n(&run_threads, __ATOMIC_RELAXED)) { while (port_music_poll(cmd, sizeof cmd)) ; usleep(300); }
    return NULL;
}
static void test_threads(void)
{
    pthread_t a, m;
    int i, h = 0;
    __atomic_store_n(&run_threads, 1, __ATOMIC_RELAXED);
    pthread_create(&a, NULL, audio_thread, NULL);
    pthread_create(&m, NULL, music_thread, NULL);
    for (i = 0; i < 20000; i++) {
        h = I_StartSound(1 + (i % 2), 100 + (i & 127), i & 255, 64 + (i & 127), 64);
        if (i % 3 == 0) I_UpdateSoundParams(h, 255, 128, 128);
        if (i % 5 == 0) I_StopSound(h);
        (void)I_SoundIsPlaying(h);
        if (i % 50 == 0) I_SetSfxVolume(i % 32);
        if (i % 700 == 0) I_SetMusicVolume(i % 32);
        if (i % 4 == 0) usleep(20);
    }
    __atomic_store_n(&run_threads, 0, __ATOMIC_RELAXED);
    pthread_join(a, NULL); pthread_join(m, NULL);
    I_SetSfxVolume(31);
    CHECK(1, "hilos");
}

int main(int argc, char **argv)
{
    FILE *f;
    int i;
    if (argc < 2) { fprintf(stderr, "uso: %s Srb2.srb\n", argv[0]); return 2; }
    f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END); wadsize = ftell(f); fseek(f, 0, SEEK_SET);
    wad = (unsigned char *)malloc((size_t)wadsize);
    if (fread(wad, 1, (size_t)wadsize, f) != (size_t)wadsize) return 2;
    fclose(f);
    nlumps = (int)((unsigned)wad[4] | wad[5] << 8 | wad[6] << 16 | (unsigned)wad[7] << 24);
    i = (int)((unsigned)wad[8] | wad[9] << 8 | wad[10] << 16 | (unsigned)wad[11] << 24);
    dir = wad + i;

    I_StartupSound();
    I_SetSfxVolume(31);
    printf("efectos con la cuenta exacta (volumen 255, centro, tono normal):\n");
    test_exact("jump", 1);        /* DSJUMP */
    test_exact("menu1", 2);       /* DSMENU1: otra frecuencia */
    { char nm[8]; int s, found = 0;
      /* un efecto de cada frecuencia que hay en el WAD */
      const char *names[] = { "spring", "telept", "pop", "itemup", "pldeth", "thok", "cgot", "lvpass", "spin", "tink" };
      for (s = 0; s < (int)(sizeof names / sizeof names[0]); s++) {
          unsigned n, rate;
          if (!prep(10 + s, names[s])) continue;
          (void)ref(10 + s, &n, &rate);
          printf("  %-8s tasa %5u Hz, %6u muestras\n", names[s], rate, n);
          if (rate == 44100 || rate == 22050 || rate == 11025) { test_exact(names[s], 10 + s); found++; }
      }
      (void)nm; CHECK(found >= 3, "efectos de prueba con tasa exacta: %d", found); }
    printf("panorama, volumen, tono:\n");  test_pan_pitch();
    printf("ciclo de vida:\n");            test_lifecycle();
    printf("musica:\n");                   test_music();
    printf("hilos (20000 vueltas):\n");    test_threads();
    I_ShutdownSound();
    printf("\n%d comprobaciones, %d fallos\n", checks, fails);
    return fails ? 1 : 0;
}
