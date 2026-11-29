/* i_port.c - capa de plataforma "generica" para SRB2 (Doom Legacy 1.30).
 *
 * Sustituye a los drivers de DOS (DJGPPDOS/) y de Linux (LINUX_X/) del codigo original:
 *   - pantalla: el motor dibuja en 8 bits (paletizado, 320x200) y aqui se entrega cada
 *     fotograma al frontend (PC de pruebas, Android, N64) con port_present().
 *   - teclado/tactil: el frontend llama a port_key(); aqui se convierten en eventos del motor.
 *   - reloj, memoria, errores, red y CD: lo minimo para una partida de un jugador.
 * Sin SDL, sin X11, sin OpenGL, sin sockets. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#if defined(__linux__) || defined(__ANDROID__)
#include <unistd.h>
#endif

#include "../engine/doomdef.h"
#include "../engine/doomstat.h"
#include "../engine/i_system.h"
#include "../engine/i_video.h"
#include "../engine/i_sound.h"
#include "../engine/i_net.h"
#include "../engine/i_joy.h"
#include "../engine/d_net.h"
#include "../engine/d_event.h"
#include "../engine/d_main.h"
#include "../engine/g_game.h"
#include "../engine/m_argv.h"
#include "../engine/m_misc.h"
#include "../engine/v_video.h"
#include "../engine/screen.h"
#include "../engine/command.h"
#include "../engine/z_zone.h"
#include "../engine/s_sound.h"
#include "port.h"

/* ====================================================================== */
/* utilidades de cadenas que el codigo de DOS da por hechas                */
/* ====================================================================== */
char *strupr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    return s;
}

char *strlwr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
    return s;
}

/* ====================================================================== */
/* sistema                                                                 */
/* ====================================================================== */
byte mb_used = 32;                      /* memoria de la "zona" del motor, en MB */
JoyType_t Joystick;

void port_set_zone_mb(int mb) { mb_used = (byte)mb; }

static int quiting = 0;
static ticcmd_t emptycmd;

void I_Tactile(int on, int off, int total) { (void)on; (void)off; (void)total; }
ticcmd_t *I_BaseTiccmd(void) { return &emptycmd; }
void I_GetFreeMem(void) {}
void I_StartupKeyboard(void) {}
void I_StartupTimer(void) {}
void I_StartupMouse(void) {}
void I_StartupMouse2(void) {}
void I_InitJoystick(void) {}
void I_OutputMsg(char *error, ...) { (void)error; }
int  I_GetKey(void) { return 0; }
void I_LocateWad(void) {}               /* el frontend ya deja el directorio de datos como actual */

byte *I_ZoneBase(int *size)
{
    byte *tmb;
    *size = (int)mb_used * 1024 * 1024;
    tmb = (byte *)calloc((size_t)*size, 1);
    if (!tmb)
        I_Error("No se pudieron reservar %d MB para el motor", (int)mb_used);
    return tmb;
}

byte *I_AllocLow(int length)
{
    byte *mem = (byte *)malloc((size_t)length);
    if (mem) memset(mem, 0, (size_t)length);
    return mem;
}

ULONG I_GetTime(void)
{
    static uint32_t base = 0;
    static int      have_base = 0;
    uint32_t        now = port_ms();
    if (!have_base) { base = now; have_base = 1; }
    return (ULONG)(((uint64_t)(now - base) * TICRATE) / 1000u);
}

void I_WaitVBL(int count)
{
    /* el motor espera aqui cuando no hay nada que hacer: dormimos un instante (no gastar bateria) */
#if defined(__linux__) || defined(__ANDROID__)
    usleep((useconds_t)count * 2000u);
#else
    uint32_t t0 = port_ms();
    while ((int)(port_ms() - t0) < count * 2) { /* espera corta */ }
#endif
}

void I_BeginRead(void) {}
void I_EndRead(void) {}

void I_GetDiskFreeSpace(INT64 *freespace) { *freespace = 0x7fffffff; }
char *I_GetUserName(void) { return NULL; }
int   I_mkdir(const char *dirname, int unixright) { return mkdir(dirname, (mode_t)unixright); }

void I_Quit(void)
{
    if (quiting) return;
    quiting = 1;
    if (demorecording) G_CheckDemoStatus();
    D_QuitNetGame();
    I_ShutdownMusic();
    I_ShutdownSound();
    I_ShutdownCD();
    M_SaveConfig(NULL);
    I_ShutdownGraphics();
    port_exit(0);
    exit(0);
}

void I_Error(char *error, ...)
{
    char    msg[512];
    va_list argptr;

    va_start(argptr, error);
    vsnprintf(msg, sizeof msg, error, argptr);
    va_end(argptr);

    if (!quiting) {
        quiting = 1;
        fprintf(stderr, "Error: %s\n", msg);
        fflush(stderr);
        port_log(msg);
    }
    port_fatal(msg);
    exit(-1);
}

/* ====================================================================== */
/* pantalla                                                                */
/* ====================================================================== */
rendermode_t rendermode = render_soft;
boolean      highcolor = false;

static uint32_t port_pal[256];
static byte    *port_direct;            /* copia final; vid.direct apunta aqui (nunca es NULL) */
static char     port_mode_name[] = "320x200";
static int      port_mode_set;
static byte     port_graphics_started;

void VID_PrepareModeList(void) {}
int  VID_NumModes(void) { return 1; }
char *VID_GetModeName(int modenum) { (void)modenum; return port_mode_name; }
int  VID_GetModeForSize(int w, int h) { (void)w; (void)h; return 0; }

int VID_SetMode(int modenum)
{
    size_t size;
    (void)modenum;

    vid.width    = BASEVIDWIDTH;
    vid.height   = BASEVIDHEIGHT;
    vid.bpp      = 1;
    vid.rowbytes = (unsigned)(vid.width * vid.bpp);
    vid.u.numpages = 1;
    vid.modenum  = 0;

    /* mismo calculo que el driver de DOS: NUMSCREENS pantallas + la barra de estado */
    size = (size_t)(vid.width * vid.height * vid.bpp * NUMSCREENS) + (size_t)(vid.width * ST_HEIGHT * vid.bpp);
    free(vid.buffer);
    vid.buffer = (byte *)calloc(size, 1);
    if (!vid.buffer)
        I_Error("Sin memoria para la pantalla (%d bytes)", (int)size);

    free(port_direct);
    port_direct = (byte *)calloc((size_t)(vid.width * vid.height), 1);
    vid.direct  = port_direct;

    vid.recalc = 1;
    port_mode_set = 1;
    return 1;
}

void I_StartupGraphics(void)
{
    if (port_graphics_started) return;
    highcolor = false;
    rendermode = render_soft;
    VID_SetMode(0);
    port_graphics_started = 1;
}

void I_ShutdownGraphics(void)
{
    port_graphics_started = 0;
}

void I_SetPalette(byte *palette)
{
    const byte *gam = gammatable[scr_gamma % 5];
    int i;
    for (i = 0; i < 256; i++) {
        unsigned r = gam[*palette++];
        unsigned g = gam[*palette++];
        unsigned b = gam[*palette++];
        port_pal[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}

void I_StartFrame(void) {}
void I_UpdateNoBlit(void) {}

void I_StartTic(void)
{
    I_GetEvent();
}

void I_FinishUpdate(void)
{
    if (!port_mode_set) return;
    port_present(vid.buffer, vid.width, vid.height, port_pal);
}

void I_ReadScreen(byte *scr)
{
    memcpy(scr, vid.buffer, (size_t)(vid.width * vid.height * vid.bpp));
}

/* ====================================================================== */
/* entrada: cola de teclas escrita por el frontend, leida por el motor     */
/* ====================================================================== */
#define KQ_SIZE 256
static volatile int kq_key[KQ_SIZE];
static volatile int kq_down[KQ_SIZE];
static volatile unsigned kq_head, kq_tail;

void port_key(int down, int engine_key)
{
    unsigned h = kq_head;
    if (h - kq_tail >= KQ_SIZE) return;                 /* cola llena: se pierde la pulsacion */
    kq_key[h % KQ_SIZE]  = engine_key;
    kq_down[h % KQ_SIZE] = down;
    __sync_synchronize();
    kq_head = h + 1;
}

void I_GetEvent(void)
{
    event_t ev;
    while (kq_tail != kq_head) {
        unsigned t = kq_tail;
        ev.type  = kq_down[t % KQ_SIZE] ? ev_keydown : ev_keyup;
        ev.data1 = kq_key[t % KQ_SIZE];
        ev.data2 = ev.data3 = 0;
        __sync_synchronize();
        kq_tail = t + 1;
        D_PostEvent(&ev);
    }
}

/* ====================================================================== */
/* sonido y musica: de momento en silencio                                  */
/* ====================================================================== */
void *I_GetSfx(sfxinfo_t *sfx) { (void)sfx; return NULL; }
void  I_FreeSfx(sfxinfo_t *sfx) { (void)sfx; }
void  I_StartupSound(void) {}
void  I_UpdateSound(void) {}
void  I_SubmitSound(void) {}
void  I_ShutdownSound(void) {}
int   I_StartSound(int id, int vol, int sep, int pitch, int priority) { (void)id; (void)vol; (void)sep; (void)pitch; (void)priority; return 0; }
void  I_StopSound(int handle) { (void)handle; }
int   I_SoundIsPlaying(int handle) { (void)handle; return 0; }
void  I_UpdateSoundParams(int handle, int vol, int sep, int pitch) { (void)handle; (void)vol; (void)sep; (void)pitch; }
void  I_InitMusic(void) {}
void  I_ShutdownMusic(void) {}
void  I_SetMusicVolume(int volume) { (void)volume; }
void  I_SetSfxVolume(int volume) { (void)volume; }
void  I_PauseSong(int handle) { (void)handle; }
void  I_ResumeSong(int handle) { (void)handle; }
int   I_RegisterSong(void *data, int len) { (void)data; (void)len; return 0; }
void  I_PlaySong(int handle, int looping) { (void)handle; (void)looping; }
void  I_StopSong(int handle) { (void)handle; }
void  I_UnRegisterSong(int handle) { (void)handle; }

/* CD de audio: no existe */
CV_PossibleValue_t cd_volume_cons_t[] = { {0, "MIN"}, {31, "MAX"}, {0, NULL} };
consvar_t cd_volume      = {"cd_volume", "31", CV_SAVE, cd_volume_cons_t};
consvar_t cdUpdate       = {"cd_update", "1", CV_SAVE};
consvar_t cv_jigglecdvol = {"jigglecdvolume", "0", CV_SAVE};
void I_InitCD(void) {}
void I_StopCD(void) {}
void I_PauseCD(void) {}
void I_ResumeCD(void) {}
void I_ShutdownCD(void) {}
void I_UpdateCD(void) {}
void I_PlayCD(int track, boolean looping) { (void)track; (void)looping; }
int  I_SetVolumeCD(int volume) { (void)volume; return 0; }

/* ====================================================================== */
/* red: solo una partida de un jugador                                     */
/* ====================================================================== */
int I_InitTcpNetwork(void);

static void Internal_Get(void)  { I_Error("Get without netgame"); }
static void Internal_Send(void) { I_Error("Send without netgame"); }
static void Internal_FreeNodenum(int nodenum) { (void)nodenum; }

void I_InitNetwork(void)
{
    I_NetGet = Internal_Get;
    I_NetSend = Internal_Send;
    I_NetShutdown = NULL;
    I_NetFreeNodenum = Internal_FreeNodenum;

    doomcom = Z_Malloc(sizeof(doomcom_t), PU_STATIC, NULL);
    memset(doomcom, 0, sizeof(doomcom_t));
    doomcom->id = DOOMCOM_ID;
    netgame = false;
    server = true;
    multiplayer = false;
    doomcom->numplayers = doomcom->numnodes = 1;
    doomcom->deathmatch = false;
    doomcom->gametype = false;
    doomcom->consoleplayer = 0;
    doomcom->ticdup = 1;
    doomcom->extratics = 0;
}

/* ====================================================================== */
/* arranque                                                                */
/* ====================================================================== */
int port_run(int argc, char **argv)
{
    myargc = argc;
    myargv = argv;
    D_DoomMain();
    D_DoomLoop();
    return 0;
}
