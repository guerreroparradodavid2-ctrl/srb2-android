/* snd_mixer.c - sonido y musica de SRB2 para la capa de plataforma (comun a todos los frontends).
 *
 * EFECTOS: el motor guarda cada efecto como un lump "DSxxxxxx" en formato DMX (cabecera de 8 bytes:
 *   u16 formato=3, u16 frecuencia, u32 numero de muestras; despues audio mono de 8 bits sin signo,
 *   con 16 bytes de relleno al principio y al final). Este mezclador reproduce hasta 32 voces a la vez
 *   con volumen, panorama (sep) y tono (pitch) como Doom, y las convierte a PCM de 16 bits estereo a
 *   PORT_AUDIO_RATE. port_audio_mix() la llama el hilo de audio del frontend (Android: AudioTrack;
 *   N64: la interrupcion de audio). Todo se hace con enteros: no hay coma flotante al mezclar.
 *
 * MUSICA: los lumps "D_xxxxxx" de SRB2 Demo 4 son ficheros MIDI normales. Aqui solo se guardan en un
 *   archivo (music_N.mid, en la carpeta actual) y se avisa al frontend con ordenes de texto sencillas
 *   que el frontend lee con port_music_poll():
 *       "P N L"  tocar music_N.mid (L=1: en bucle)    "S" parar    "A" pausa    "R" seguir
 *       "V v"    volumen de la musica, 0..31
 *   Quien toque el MIDI (en Android, MediaPlayer) es cosa del frontend.
 *
 * Los hilos: el motor llama a I_StartSound & co desde su hilo y el audio llama a port_audio_mix desde
 *   otro. Un unico cerrojo protege las voces; en plataformas sin hilos (N64) se define PORT_NO_THREADS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "../engine/doomdef.h"
#include "../engine/doomstat.h"
#include "../engine/i_sound.h"
#include "../engine/s_sound.h"
#include "../engine/sounds.h"
#include "../engine/w_wad.h"
#include "../engine/z_zone.h"
#include "port.h"

#ifdef PORT_NO_THREADS
#define SND_LOCK()
#define SND_UNLOCK()
#else
#include <pthread.h>
static pthread_mutex_t snd_mutex = PTHREAD_MUTEX_INITIALIZER;
#define SND_LOCK()   pthread_mutex_lock(&snd_mutex)
#define SND_UNLOCK() pthread_mutex_unlock(&snd_mutex)
#endif

#define NVOICES     32          /* voces simultaneas (el motor usa 16 canales como mucho) */
#define HANDLE_BITS 6           /* el "handle" que ve el motor = serie<<6 | numero de voz */
#define CHUNK       512         /* fotogramas que se mezclan de una vez */

typedef struct {
    const unsigned char *pcm;   /* muestras de 8 bits sin signo */
    unsigned len;               /* numero de muestras utiles */
    unsigned idx, frac;         /* posicion: parte entera + 16 bits de fraccion */
    unsigned step;              /* avance por cada muestra de salida (16.16) */
    unsigned rate;              /* frecuencia de la muestra */
    int      lg, rg;            /* ganancia izquierda/derecha, 0..255 */
    unsigned serial;            /* 0 = voz libre */
    unsigned order;             /* orden de arranque (para robar la mas antigua) */
} voice_t;

static voice_t   voice[NVOICES];
static unsigned  serial_ctr, order_ctr;
static int       snd_on, mus_on;
static int       master = 256;           /* volumen general de efectos, 0..256 (256 = 1.0) */
static unsigned  pitch_mul[256];         /* 65536 * 2^((pitch-128)/64) */
static int       tables_ready;
static unsigned  sfx_size[NUMSFX];       /* tamano en bytes del lump de cada efecto cargado */

/* ---------------------------------------------------------------------- */
/* efectos                                                                  */
/* ---------------------------------------------------------------------- */

static void make_tables(void)
{
    int p;
    if (tables_ready) return;
    for (p = 0; p < 256; p++)
        pitch_mul[p] = (unsigned)(65536.0 * pow(2.0, (p - 128) / 64.0) + 0.5);
    tables_ready = 1;
}

void *I_GetSfx(sfxinfo_t *sfx)
{
    int lump, idx;
    void *p;

    if (!sfx || !sfx->name) return NULL;
    lump = S_GetSfxLumpNum(sfx);                 /* "ds<nombre>", o "dspistol" si no existe */
    p = W_CacheLumpNum(lump, PU_STATIC);         /* se queda en memoria: las voces apuntan a el */
    idx = (int)(sfx - S_sfx);
    if (idx > 0 && idx < NUMSFX) sfx_size[idx] = (unsigned)W_LumpLength(lump);
    sfx->lumpnum = lump;
    return p;
}

void I_FreeSfx(sfxinfo_t *sfx) { (void)sfx; }   /* los efectos no se liberan (PU_STATIC) */

void I_StartupSound(void)
{
    int i;
    make_tables();
    SND_LOCK();
    for (i = 0; i < NVOICES; i++) voice[i].serial = 0;
    snd_on = !nosound;
    SND_UNLOCK();
}

void I_UpdateSound(void) {}      /* el audio lo pide el hilo del frontend (port_audio_mix) */
void I_SubmitSound(void) {}

void I_ShutdownSound(void)
{
    int i;
    SND_LOCK();
    snd_on = 0;
    for (i = 0; i < NVOICES; i++) voice[i].serial = 0;
    SND_UNLOCK();
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Volumen (0..255), panorama (0=izq, 255=der) y tono (128=normal) -> ganancias y avance. */
static void voice_params(voice_t *v, int vol, int sep, int pitch)
{
    unsigned long long base;
    vol   = clampi(vol, 0, 255);
    sep   = clampi(sep, 0, 255);
    pitch = clampi(pitch, 0, 255);
    /* el panorama de Doom: izq = vol - vol*sep^2/65536, der = vol - vol*(sep-256)^2/65536 */
    v->lg = vol - (vol * sep * sep) / 65536;
    v->rg = vol - (vol * (sep - 256) * (sep - 256)) / 65536;
    base = ((unsigned long long)v->rate << 16) / PORT_AUDIO_RATE;
    v->step = (unsigned)((base * pitch_mul[pitch]) >> 16);
    if (v->step < 1) v->step = 1;
}

int I_StartSound(int id, int vol, int sep, int pitch, int priority)
{
    sfxinfo_t *s;
    const unsigned char *lump;
    unsigned size, count, rate;
    voice_t *v;
    int i, oldest, handle;
    (void)priority;

    if (!snd_on || id <= 0 || id >= NUMSFX) return -1;
    s = &S_sfx[id];
    if (s->link) s = s->link;                    /* los sonidos "enlazados" usan los datos del original */
    lump = (const unsigned char *)s->data;
    i = (int)(s - S_sfx);
    if (i <= 0 || i >= NUMSFX) return -1;
    size = sfx_size[i];
    if (!lump || size < 8) return -1;

    /* cabecera DMX: formato 3, frecuencia, muestras (siempre en little-endian) */
    if (lump[0] != 3 || lump[1] != 0) return -1; /* no es un sonido DMX */
    rate  = (unsigned)lump[2] | ((unsigned)lump[3] << 8);
    count = (unsigned)lump[4] | ((unsigned)lump[5] << 8) | ((unsigned)lump[6] << 16) | ((unsigned)lump[7] << 24);
    if (count > size - 8) count = size - 8;
    if (rate < 4000 || rate > 96000) rate = 11025;
    if (count > 32) { lump += 8 + 16; count -= 32; }   /* sin el relleno de 16 bytes de cada extremo */
    else            { lump += 8; }
    if (count < 2) return -1;

    SND_LOCK();
    v = NULL;
    for (i = 0; i < NVOICES; i++)
        if (!voice[i].serial) { v = &voice[i]; break; }
    if (!v) {                                    /* todas ocupadas: se roba la mas antigua */
        oldest = 0;
        for (i = 1; i < NVOICES; i++)
            if ((int)(voice[i].order - voice[oldest].order) < 0) oldest = i;
        v = &voice[oldest];
    }
    v->pcm  = lump;
    v->len  = count;
    v->idx  = 0;
    v->frac = 0;
    v->rate = rate;
    voice_params(v, vol, sep, pitch);
    v->order = ++order_ctr;
    serial_ctr = (serial_ctr + 1) & 0x3FFFFF;
    if (!serial_ctr) serial_ctr = 1;
    v->serial = serial_ctr;
    handle = (int)((v->serial << HANDLE_BITS) | (unsigned)(v - voice));
    SND_UNLOCK();
    return handle;
}

/* devuelve la voz del handle (o NULL si ya no existe); con el cerrojo cogido */
static voice_t *voice_of(int handle)
{
    unsigned h = (unsigned)handle;
    unsigned n = h & ((1u << HANDLE_BITS) - 1);
    if (handle <= 0 || n >= NVOICES) return NULL;
    if (voice[n].serial == 0 || voice[n].serial != (h >> HANDLE_BITS)) return NULL;
    return &voice[n];
}

void I_StopSound(int handle)
{
    voice_t *v;
    SND_LOCK();
    v = voice_of(handle);
    if (v) v->serial = 0;
    SND_UNLOCK();
}

int I_SoundIsPlaying(int handle)
{
    int r;
    SND_LOCK();
    r = voice_of(handle) != NULL;
    SND_UNLOCK();
    return r;
}

void I_UpdateSoundParams(int handle, int vol, int sep, int pitch)
{
    voice_t *v;
    SND_LOCK();
    v = voice_of(handle);
    if (v) voice_params(v, vol, sep, pitch);
    SND_UNLOCK();
}

void I_SetSfxVolume(int volume)       /* 0..31 */
{
    SND_LOCK();
    /* curva de raiz cuadrada (el oido no es lineal): el volumen que trae el motor por defecto (15 de 31)
     * queda en el 70 % y no en el 48 %; el maximo (31) sigue siendo 256 = "tal cual". */
    master = (int)(256.0 * sqrt(clampi(volume, 0, 31) / 31.0) + 0.5);
    SND_UNLOCK();
}

/* Limitador suave: un efecto solo no pasa de +-24576, pero varios a la vez si; en vez de recortar de golpe
 * (chasquidos) se aprietan poco a poco hacia +-32767 a partir de +-28000. */
static int soft(int x)
{
    long long e;
    if (x > 28000)  { e = (long long)x - 28000;  return 28000 + (int)(e * 4767 / (e + 4767)); }
    if (x < -28000) { e = -28000 - (long long)x; return -28000 - (int)(e * 4767 / (e + 4767)); }
    return x;
}

/* Mezcla "frames" fotogramas estereo (izq, der, izq, der...) de 16 bits a PORT_AUDIO_RATE. */
static int mixbuf[CHUNK * 2];

static void mix_chunk(short *out, int n)
{
    int i, j, l, r;
    voice_t *v;

    memset(mixbuf, 0, (size_t)n * 2 * sizeof(int));
    for (i = 0; i < NVOICES; i++) {
        v = &voice[i];
        if (!v->serial) continue;
        for (j = 0; j < n; j++) {
            unsigned i0 = v->idx;
            int s0, s1, s;
            if (i0 >= v->len) { v->serial = 0; break; }          /* se acabo el sonido */
            s0 = (int)v->pcm[i0] - 128;
            s1 = (i0 + 1 < v->len) ? (int)v->pcm[i0 + 1] - 128 : s0;
            s  = s0 * 256 + (((s1 - s0) * (int)v->frac) >> 8);   /* interpolacion lineal, 8.8 bits */
            mixbuf[2 * j]     += s * v->lg;                      /* maximo 32 voces * 127*256*255 < 2^31 */
            mixbuf[2 * j + 1] += s * v->rg;
            v->frac += v->step;
            v->idx  += v->frac >> 16;
            v->frac &= 0xFFFF;
        }
    }
    for (j = 0; j < n; j++) {
        l = (int)(((long long)mixbuf[2 * j]     * master) >> 16);   /* >>8 de la escala 8.8 y >>8 del volumen general */
        r = (int)(((long long)mixbuf[2 * j + 1] * master) >> 16);
        out[2 * j]     = (short)clampi(soft(l), -32768, 32767);
        out[2 * j + 1] = (short)clampi(soft(r), -32768, 32767);
    }
}

int port_audio_mix(short *out, int frames)
{
    int done = 0;
    if (frames <= 0) return 0;
    SND_LOCK();
    while (done < frames) {
        int n = frames - done;
        if (n > CHUNK) n = CHUNK;
        mix_chunk(out + 2 * done, n);
        done += n;
    }
    SND_UNLOCK();
    return frames;
}

/* ---------------------------------------------------------------------- */
/* musica (MIDI): ordenes de texto para el frontend                         */
/* ---------------------------------------------------------------------- */

#define MQ_SIZE   16
#define MQ_LEN    32
#define MAXSONGS  8

static char     mq[MQ_SIZE][MQ_LEN];
static unsigned mq_head, mq_tail;
static struct { unsigned char *data; int len; } songs[MAXSONGS];
static unsigned mus_seq;
static int      mus_playing;
static int      last_mvol = -1;

static void mq_push(const char *s)
{
    SND_LOCK();
    if (mq_head - mq_tail >= MQ_SIZE) mq_tail++;             /* llena: se pierde la orden mas vieja */
    strncpy(mq[mq_head % MQ_SIZE], s, MQ_LEN - 1);
    mq[mq_head % MQ_SIZE][MQ_LEN - 1] = 0;
    mq_head++;
    SND_UNLOCK();
}

int port_music_poll(char *cmd, int n)
{
    int r = 0;
    if (n < 1) return 0;
    SND_LOCK();
    if (mq_tail != mq_head) {
        strncpy(cmd, mq[mq_tail % MQ_SIZE], (size_t)n - 1);
        cmd[n - 1] = 0;
        mq_tail++;
        r = 1;
    }
    SND_UNLOCK();
    return r;
}

static void song_path(char *buf, size_t n, unsigned seq) { snprintf(buf, n, "music_%u.mid", seq); }

void I_InitMusic(void)
{
    mus_on = !nomusic;
    last_mvol = -1;
}

void I_ShutdownMusic(void)
{
    int i;
    if (mus_playing) mq_push("S");
    mus_playing = 0;
    for (i = 0; i < MAXSONGS; i++) {
        free(songs[i].data);
        songs[i].data = NULL;
    }
}

void I_SetMusicVolume(int volume)     /* 0..31 */
{
    char cmd[MQ_LEN];
    volume = clampi(volume, 0, 31);
    if (volume == last_mvol) return;
    last_mvol = volume;
    snprintf(cmd, sizeof cmd, "V %d", volume);
    mq_push(cmd);
}

void I_PauseSong(int handle)  { (void)handle; if (mus_playing) mq_push("A"); }
void I_ResumeSong(int handle) { (void)handle; if (mus_playing) mq_push("R"); }

int I_RegisterSong(void *data, int len)
{
    int i;
    if (!mus_on || !data || len < 14) return 0;
    if (memcmp(data, "MThd", 4) != 0) return 0;               /* solo MIDI estandar */
    for (i = 0; i < MAXSONGS; i++)
        if (!songs[i].data) {
            songs[i].data = (unsigned char *)malloc((size_t)len);
            if (!songs[i].data) return 0;
            memcpy(songs[i].data, data, (size_t)len);
            songs[i].len = len;
            return i + 1;
        }
    return 0;
}

void I_PlaySong(int handle, int looping)
{
    char path[64], cmd[MQ_LEN];
    FILE *f;
    size_t w;

    if (handle < 1 || handle > MAXSONGS || !songs[handle - 1].data) return;
    mus_seq++;
    song_path(path, sizeof path, mus_seq);
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "musica: no se pudo escribir %s\n", path); return; }
    w = fwrite(songs[handle - 1].data, 1, (size_t)songs[handle - 1].len, f);
    fclose(f);
    if (w != (size_t)songs[handle - 1].len) { remove(path); return; }
    if (mus_seq > 3) {                                          /* borra los antiguos */
        song_path(path, sizeof path, mus_seq - 3);
        remove(path);
    }
    snprintf(cmd, sizeof cmd, "P %u %d", mus_seq, looping ? 1 : 0);
    mq_push(cmd);
    mus_playing = 1;
}

void I_StopSong(int handle)
{
    (void)handle;
    if (mus_playing) mq_push("S");
    mus_playing = 0;
}

void I_UnRegisterSong(int handle)
{
    if (handle < 1 || handle > MAXSONGS) return;
    free(songs[handle - 1].data);
    songs[handle - 1].data = NULL;
}
