/* n64_rom.c - lee Srb2.srb directamente del cartucho (DMA de la PI), sin sistema de ficheros.
 *
 * Solo existe un "fichero": srb2.srb. Cualquier otro nombre (sonic.plr, menuitem.dll...) devuelve
 * "no existe", y el motor ya sabe seguir sin ellos. El WAD se deja SIN tocar (little endian, como
 * viene en el PC): el motor ya convierte con SHORT()/LONG() lo que lee. */

#include <libdragon.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#include "n64_rom.h"

#define ROM_FD       100                /* manejador falso (el de libdragon son 0..9) */
#define BOUNCE_SIZE  16384              /* multiplo de 16 (linea de cache de la N64) */

static uint8_t  bounce[BOUNCE_SIZE] __attribute__((aligned(16)));
static int      rom_state;              /* 0 = sin mirar, 1 = hay WAD, -1 = no hay WAD */
static uint32_t wad_size;               /* bytes del WAD: fin del directorio */
static uint32_t rom_pos;                /* posicion actual de lectura dentro del WAD */
static int      rom_open_flag;

/* DMA de la ROM a RAM. "dst" alineado a 16, "rom_off" par, "len" multiplo de 16.
 * dma_read() no toca la cache: antes hay que vaciarla/invalidarla en el destino. */
static void rom_dma(void *dst, uint32_t rom_off, uint32_t len)
{
    data_cache_hit_writeback_invalidate(dst, len);
    dma_read(dst, rom_off, len);
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Mira la cabecera del WAD que va detras del programa. */
static int rom_probe(void)
{
    uint32_t numlumps, infoofs;

    if (rom_state)
        return rom_state > 0;

    rom_dma(bounce, N64_WAD_ROM_OFFSET, 16);
    numlumps = rd32le(bounce + 4);
    infoofs  = rd32le(bounce + 8);
    if ((memcmp(bounce, "IWAD", 4) != 0 && memcmp(bounce, "PWAD", 4) != 0) ||
        numlumps == 0 || numlumps > 100000u || infoofs < 12u || infoofs > 0x08000000u) {
        rom_state = -1;
        return 0;
    }
    wad_size = infoofs + numlumps * 16u;    /* el directorio va al final del WAD */
    rom_state = 1;
    return 1;
}

int n64rom_has_wad(void)
{
    return rom_probe();
}

/* Nombre sin carpetas. */
static const char *base_name(const char *path)
{
    const char *b = path;
    const char *p;
    for (p = path; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':')
            b = p + 1;
    return b;
}

static int is_wad_name(const char *name)
{
    return name && strcasecmp(base_name(name), "srb2.srb") == 0;
}

int n64rom_open(const char *name, int flags, ...)
{
    (void)flags;
    if (!is_wad_name(name) || !rom_probe()) {
        errno = ENOENT;
        return -1;
    }
    rom_pos = 0;
    rom_open_flag = 1;
    return ROM_FD;
}

int n64rom_close(int fd)
{
    if (fd != ROM_FD) {
        errno = EBADF;
        return -1;
    }
    rom_open_flag = 0;
    return 0;
}

ssize_t n64rom_read(int fd, void *buf, size_t n)
{
    size_t done = 0;
    uint8_t *dst = (uint8_t *)buf;

    if (fd != ROM_FD || !rom_open_flag) {
        errno = EBADF;
        return -1;
    }
    if (rom_pos >= wad_size)
        return 0;
    if (n > (size_t)(wad_size - rom_pos))
        n = (size_t)(wad_size - rom_pos);

    while (done < n) {
        uint32_t abs_off = N64_WAD_ROM_OFFSET + rom_pos + (uint32_t)done;
        uint32_t start   = abs_off & ~1u;               /* la PI exige direccion de ROM par */
        uint32_t skip    = abs_off - start;             /* 0 o 1 */
        uint32_t chunk   = (uint32_t)(n - done);
        uint32_t want;

        if (chunk > BOUNCE_SIZE - 16u)
            chunk = BOUNCE_SIZE - 16u;
        want = (skip + chunk + 15u) & ~15u;             /* multiplo de 16, cabe en bounce */
        rom_dma(bounce, start, want);
        memcpy(dst + done, bounce + skip, chunk);
        done += chunk;
    }
    rom_pos += (uint32_t)n;
    return (ssize_t)n;
}

off_t n64rom_lseek(int fd, off_t off, int whence)
{
    long long np;

    if (fd != ROM_FD || !rom_open_flag) {
        errno = EBADF;
        return (off_t)-1;
    }
    switch (whence) {
    case SEEK_SET: np = off; break;
    case SEEK_CUR: np = (long long)rom_pos + off; break;
    case SEEK_END: np = (long long)wad_size + off; break;
    default: errno = EINVAL; return (off_t)-1;
    }
    if (np < 0) {
        errno = EINVAL;
        return (off_t)-1;
    }
    rom_pos = (uint32_t)np;
    return (off_t)np;
}

int n64rom_fstat(int fd, struct stat *st)
{
    if (fd != ROM_FD || !rom_open_flag) {
        errno = EBADF;
        return -1;
    }
    memset(st, 0, sizeof *st);
    st->st_size = (off_t)wad_size;
    st->st_mode = S_IFREG | 0444;
    return 0;
}

int n64rom_access(const char *name, int mode)
{
    (void)mode;
    if (is_wad_name(name) && rom_probe())
        return 0;
    errno = ENOENT;
    return -1;
}

char *n64rom_getcwd(char *buf, size_t n)
{
    if (!buf || n < 2) {
        errno = ERANGE;
        return NULL;
    }
    buf[0] = '.';
    buf[1] = 0;
    return buf;
}

/* ---- lo que el motor llama y libdragon/newlib no traen (no hay carpetas ni permisos de ficheros) ----
 * Se definen con etiqueta de ensamblador (sin prototipo de C) para no chocar con las cabeceras de newlib.
 * Solo los usa el codigo de transferencia de ficheros por red (d_netfil.c) y el volcado de pantalla (m_misc.c),
 * que en la N64 no hacen nada.
 * Son "weak": la version "preview" de libdragon ya trae su propio utime(); si existe, manda la suya y no hay
 * error de "multiple definition" al enlazar. */
#define DEBIL __attribute__((weak))
int   n64_chdir(const char *path)                 __asm__("chdir") DEBIL;
void *n64_opendir(const char *path)               __asm__("opendir") DEBIL;
void *n64_readdir(void *dir)                      __asm__("readdir") DEBIL;
int   n64_closedir(void *dir)                     __asm__("closedir") DEBIL;
int   n64_utime(const char *path, const void *t)  __asm__("utime") DEBIL;
int   n64_access(const char *path, int mode)      __asm__("access") DEBIL;

int   n64_chdir(const char *path)                { (void)path; errno = ENOENT; return -1; }
void *n64_opendir(const char *path)              { (void)path; errno = ENOENT; return NULL; }
void *n64_readdir(void *dir)                     { (void)dir; return NULL; }
int   n64_closedir(void *dir)                    { (void)dir; return 0; }
int   n64_utime(const char *path, const void *t) { (void)path; (void)t; errno = ENOENT; return -1; }
int   n64_access(const char *path, int mode)     { return n64rom_access(path, mode); }
