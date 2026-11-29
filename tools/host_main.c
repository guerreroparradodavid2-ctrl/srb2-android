/* host_main.c - frontend de pruebas para PC (Linux): sin ventana.
 * Entrega los fotogramas del motor a archivos .ppm y simula teclas con un guion.
 *   HOST_OUT=carpeta   donde escribir las capturas (por defecto .)
 *   HOST_SHOTS=3000,6000   capturas a esos milisegundos
 *   HOST_KEYS=2000:d:UP,5000:u:UP   tecla (d=pulsar, u=soltar) a esos milisegundos
 *   HOST_RUN_MS=8000   cerrar pasado ese tiempo */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../platform/port.h"
#include "../engine/keys.h"

static const char *outdir = ".";
static uint32_t t_start;

uint32_t port_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

void port_log(const char *line) { fprintf(stderr, "[log] %s\n", line); }
void port_fatal(const char *msg) { fprintf(stderr, "[FATAL] %s\n", msg); }
void port_exit(int code) { exit(code); }

static void dump(const uint8_t *fb, int w, int h, const uint32_t *pal, const char *name)
{
    char path[512];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s/%s", outdir, name);
    f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        uint32_t c = pal[fb[i]];
        fputc((c >> 16) & 255, f); fputc((c >> 8) & 255, f); fputc(c & 255, f);
    }
    fclose(f);
}

static int keycode(const char *n)
{
    if (!strcmp(n, "UP")) return KEY_UPARROW;
    if (!strcmp(n, "DOWN")) return KEY_DOWNARROW;
    if (!strcmp(n, "LEFT")) return KEY_LEFTARROW;
    if (!strcmp(n, "RIGHT")) return KEY_RIGHTARROW;
    if (!strcmp(n, "ENTER")) return KEY_ENTER;
    if (!strcmp(n, "ESC")) return KEY_ESCAPE;
    if (!strcmp(n, "SPACE")) return KEY_SPACE;
    if (!strcmp(n, "TAB")) return KEY_TAB;
    if (!strcmp(n, "F1")) return KEY_F1;
    if (strlen(n) == 1) return n[0] >= 'A' && n[0] <= 'Z' ? n[0] + 32 : n[0];
    return 0;
}

typedef struct { uint32_t ms; int down; int key; int done; } KeyEv;
static KeyEv kevs[256];
static int nkev;
static uint32_t shots[64];
static int nshots, shot_done[64];
static uint32_t run_ms = 10000;
static int frames;

static void parse_env(void)
{
    const char *s;
    if ((s = getenv("HOST_OUT"))) outdir = s;
    if ((s = getenv("HOST_RUN_MS"))) run_ms = (uint32_t)atoi(s);
    if ((s = getenv("HOST_SHOTS"))) {
        char *c = strdup(s), *p = strtok(c, ",");
        while (p && nshots < 64) { shots[nshots++] = (uint32_t)atoi(p); p = strtok(NULL, ","); }
    }
    if ((s = getenv("HOST_KEYS"))) {
        char *c = strdup(s), *p = strtok(c, ",");
        while (p && nkev < 256) {
            unsigned ms; char dir; char name[32];
            if (sscanf(p, "%u:%c:%31s", &ms, &dir, name) == 3) {
                kevs[nkev].ms = ms; kevs[nkev].down = (dir == 'd'); kevs[nkev].key = keycode(name); nkev++;
            }
            p = strtok(NULL, ",");
        }
    }
}

void port_present(const uint8_t *fb, int w, int h, const uint32_t *pal)
{
    uint32_t now;
    int i;
    if (!t_start) { t_start = port_ms(); parse_env(); }
    now = port_ms() - t_start;
    frames++;
    for (i = 0; i < nkev; i++)
        if (!kevs[i].done && now >= kevs[i].ms) { kevs[i].done = 1; port_key(kevs[i].down, kevs[i].key); }
    for (i = 0; i < nshots; i++)
        if (!shot_done[i] && now >= shots[i]) {
            char name[64];
            shot_done[i] = 1;
            snprintf(name, sizeof name, "shot_%05u.ppm", shots[i]);
            dump(fb, w, h, pal, name);
            fprintf(stderr, "[host] captura %s (fotograma %d)\n", name, frames);
        }
    if (now >= run_ms) {
        fprintf(stderr, "[host] fin: %d fotogramas en %u ms\n", frames, now);
        exit(0);
    }
    usleep(1000);
}

int main(int argc, char **argv)
{
    return port_run(argc, argv);
}
