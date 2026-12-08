/* n64_main.c - frontend de la Nintendo 64 (libdragon): arranque, pantalla, mando, reloj y errores.
 *
 * Solo usa la CPU (VI + PI + SI): ni RSP ni RDP, asi que funciona igual en emuladores sencillos.
 * Pantalla: el motor dibuja 320x200 de 8 bits; aqui se convierte con la paleta a RGBA5551 y se muestra.
 * Memoria: la consola trae 4 MB (SIN Expansion Pak). Aunque haya Expansion Pak se cuenta con 4 MB. */

#include <libdragon.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "port.h"
#include "n64_rom.h"
#include "../engine/keys.h"

/* ---- memoria ------------------------------------------------------------ */
#define RAM_4MB          (4u * 1024u * 1024u)
#define STACK_RESERVE    (64u * 1024u)          /* igual que STACK_SIZE de libdragon */
#define ZONE_RESERVE_KB  768                    /* montón libre fuera de la zona: pantalla del motor (260), drawsegs, visplanes (5 KB c/u), lumpinfo... Probado: con 520 se quedaba sin memoria al cargar el nivel */
#define ZONE_MIN_KB      1024
#define ZONE_MAX_KB      3072

/* ---- pantalla ----------------------------------------------------------- */
static uint16_t pal16[256];
static int      video_ready;
static int      engine_drew;                    /* el motor ya ha pintado algun fotograma */

#define TXT_COLS 39
#define TXT_ROWS 24

static void text_screen(uint32_t bg, const char *const *lines, int n)
{
    surface_t *d;
    int i;

    if (!video_ready)
        return;
    d = display_get();
    graphics_fill_screen(d, bg);
    graphics_set_color(graphics_make_color(255, 255, 255, 255), bg);
    for (i = 0; i < n && i < TXT_ROWS; i++)
        graphics_draw_text(d, 4, 4 + 8 * i, lines[i]);
    display_show(d);
}

/* Parte un texto en lineas de TXT_COLS caracteres (respeta los saltos de linea). */
static int wrap_text(const char *msg, char out[][TXT_COLS + 1], int maxrows)
{
    int row = 0, col = 0;
    const char *p;

    out[0][0] = 0;
    for (p = msg; *p && row < maxrows; p++) {
        if (*p == '\n' || col >= TXT_COLS) {
            out[row][col] = 0;
            row++;
            col = 0;
            if (row >= maxrows)
                break;
            out[row][0] = 0;
            if (*p == '\n')
                continue;
        }
        if ((unsigned char)*p >= 32 && (unsigned char)*p < 127)
            out[row][col++] = *p;
    }
    if (row < maxrows) {
        out[row][col] = 0;
        row++;
    }
    return row;
}

static void show_message(const char *title, const char *msg, int red)
{
    static char rows[TXT_ROWS][TXT_COLS + 1];
    const char *lines[TXT_ROWS];
    int n, i;

    strncpy(rows[0], title, TXT_COLS);
    rows[0][TXT_COLS] = 0;
    rows[1][0] = 0;
    n = 2 + wrap_text(msg, &rows[2], TXT_ROWS - 2);
    for (i = 0; i < n; i++)
        lines[i] = rows[i];
    text_screen(red ? graphics_make_color(150, 0, 0, 255) : graphics_make_color(0, 0, 96, 255), lines, n);
}

void port_present(const uint8_t *fb, int w, int h, const uint32_t *pal)
{
    surface_t *d;
    uint16_t *dst;
    int i, x, y, stride16, cw, ch;

    if (!video_ready)
        return;
    engine_drew = 1;

    for (i = 0; i < 256; i++) {
        uint32_t c = pal[i];
        uint32_t r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        pal16[i] = (uint16_t)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1);
    }

    d = display_get();
    dst = (uint16_t *)d->buffer;
    stride16 = d->stride / 2;
    cw = w < (int)d->width ? w : (int)d->width;
    ch = h < (int)d->height ? h : (int)d->height;
    cw &= ~1;

    for (y = 0; y < ch; y++) {
        const uint8_t *s = fb + y * w;
        uint32_t *o = (uint32_t *)(dst + y * stride16);
        for (x = 0; x < cw; x += 2)
            *o++ = ((uint32_t)pal16[s[x]] << 16) | pal16[s[x + 1]];
    }
    display_show(d);
}

/* ---- reloj ---------------------------------------------------------------- */
uint32_t port_ms(void)
{
    return (uint32_t)get_ticks_ms();
}

/* ---- registro y errores ---------------------------------------------------- */
void port_log(const char *line)
{
    fprintf(stderr, "%s\n", line);
}

void port_fatal(const char *msg)
{
    fprintf(stderr, "ERROR: %s\n", msg);
    show_message("SRB2 N64 - ERROR", msg, 1);
    for (;;) { /* parado: se ve el mensaje en pantalla; hay que reiniciar la consola */ }
}

void port_exit(int code)
{
    (void)code;
    show_message("SRB2 N64", "Fin. Reinicia la consola.", 0);
    for (;;) { }
}

/* ---- mando ----------------------------------------------------------------- */
#define STICK_ON 30                             /* desde aqui (de 80) la palanca cuenta como flecha */

enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_JUMP, K_SPIN, K_RING, K_START, K_SLEFT, K_SRIGHT, K_YES, K_NO, K_NUM };

static unsigned char key_down[K_NUM];
static int jump_key = '/', spin_key = '.';     /* teclas que se enviaron al pulsar A y B */

static void set_key(int idx, int want, int engine_key)
{
    if (want == key_down[idx])
        return;
    key_down[idx] = (unsigned char)want;
    port_key(want, engine_key);
}

void port_poll(void)
{
    joypad_inputs_t in;
    int menu, a, b, up, down, left, right;

    joypad_poll();
    if (!joypad_is_connected(JOYPAD_PORT_1))
        return;
    in = joypad_get_inputs(JOYPAD_PORT_1);
    menu = port_menu_active();

    up    = in.btn.d_up    || in.stick_y >  STICK_ON;
    down  = in.btn.d_down  || in.stick_y < -STICK_ON;
    left  = in.btn.d_left  || in.stick_x < -STICK_ON;
    right = in.btn.d_right || in.stick_x >  STICK_ON;
    a = in.btn.a || in.btn.r;
    b = in.btn.b || in.btn.l;

    set_key(K_UP,    up,    KEY_UPARROW);
    set_key(K_DOWN,  down,  KEY_DOWNARROW);
    set_key(K_LEFT,  left,  KEY_LEFTARROW);
    set_key(K_RIGHT, right, KEY_RIGHTARROW);

    /* A: saltar en el juego, Enter en los menus. B: girar/rodar en el juego, Escape (atras) en los menus. */
    if (a && !key_down[K_JUMP])  jump_key = menu ? KEY_ENTER  : '/';
    if (b && !key_down[K_SPIN])  spin_key = menu ? KEY_ESCAPE : '.';
    set_key(K_JUMP, a, jump_key);
    set_key(K_SPIN, b, spin_key);

    set_key(K_RING,   in.btn.z,       KEY_CTRL);        /* lanzar anillo */
    set_key(K_START,  in.btn.start,   KEY_ESCAPE);      /* menu / atras */
    set_key(K_SLEFT,  in.btn.c_left,  ',');             /* desplazarse a la izquierda */
    set_key(K_SRIGHT, in.btn.c_right, KEY_SPACE);       /* desplazarse a la derecha */
    set_key(K_YES,    in.btn.c_up,    'y');             /* responder "si" a las preguntas */
    set_key(K_NO,     in.btn.c_down,  'n');             /* responder "no" */
}

/* ---- sonido: de momento sin sonido en la N64 ------------------------------------ */

/* ---- memoria de la zona --------------------------------------------------------- */
static int pick_zone_kb(void)
{
    uintptr_t now = (uintptr_t)sbrk(0);
    uintptr_t top = 0x80000000u + RAM_4MB - STACK_RESERVE;
    long avail_kb = (top > now) ? (long)((top - now) >> 10) : 0;
    long kb = avail_kb - ZONE_RESERVE_KB;

    fprintf(stderr, "heap libre: %ld KB (memoria de la consola: %d KB)\n", avail_kb, get_memory_size() / 1024);
    if (kb < ZONE_MIN_KB) kb = ZONE_MIN_KB;
    if (kb > ZONE_MAX_KB) kb = ZONE_MAX_KB;
    return (int)kb;
}

int main(void)
{
    static char *argv[] = { "srb2", "-nosound", "-nomusic", NULL };   /* sin sonido de momento: con sonido no caben los 4 MB */

    debug_init_isviewer();
    display_init((resolution_t){ 320, 200, false }, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_DISABLED);
    video_ready = 1;
    joypad_init();
    timer_init();

    show_message("SRB2 N64", "Arrancando el motor...", 0);

    if (!n64rom_has_wad())
        port_fatal("No encuentro Srb2.srb dentro de la ROM.\n\n"
                   "La ROM tiene que ser engine.z64 relleno hasta 4 MB + Srb2.srb "
                   "(usa tools/montar_rom_n64.sh).");

    port_set_zone_kb(pick_zone_kb());
    port_run(3, argv);
    port_fatal("El motor ha terminado de forma inesperada.");
    return 0;
}
