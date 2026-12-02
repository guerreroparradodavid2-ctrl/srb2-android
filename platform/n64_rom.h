/* n64_rom.h - el WAD (Srb2.srb) va DENTRO de la ROM de la N64, justo detras del programa.
 *
 * La ROM final es:   [ engine.z64 rellenado con ceros hasta 4 MB ][ Srb2.srb tal cual ]
 * (lo monta tools/montar_rom_n64.sh en Termux; el WAD no esta en el repositorio).
 *
 * El motor lee el WAD con estas funciones en lugar de open/read/lseek/fstat (ver el bloque PORT_N64
 * de engine/w_wad.c) y comprueba que existe con access()/getcwd() (ver engine/d_main.c). */
#ifndef N64_ROM_H
#define N64_ROM_H

#include <stddef.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifndef R_OK
#define R_OK 4
#endif

/* Posicion, en bytes desde el principio de la ROM, donde empieza Srb2.srb. Ha de coincidir con
 * montar_rom_n64.sh. El programa (engine.z64) tiene que caber por debajo (menos de 4 MB). */
#define N64_WAD_ROM_OFFSET 0x400000u

int     n64rom_open(const char *name, int flags, ...);
int     n64rom_close(int fd);
ssize_t n64rom_read(int fd, void *buf, size_t n);
off_t   n64rom_lseek(int fd, off_t off, int whence);
int     n64rom_fstat(int fd, struct stat *st);
int     n64rom_access(const char *name, int mode);
char   *n64rom_getcwd(char *buf, size_t n);

/* 1 si en la ROM hay un WAD valido detras del programa (cabecera "IWAD"/"PWAD" en N64_WAD_ROM_OFFSET). */
int     n64rom_has_wad(void);

#endif
