/* n64_dir.h - tipos de carpetas y de fechas de ficheros que el codigo de red del motor (d_netfil.c) necesita para compilar.
 *
 * La N64 no tiene carpetas: la newlib de libdragon no trae <dirent.h> (da "#error") y la funcion de busqueda
 * recursiva de ficheros solo se usa para bajar ficheros por red. Las funciones las pone platform/n64_rom.c y
 * siempre fallan ("no existe"). Aqui solo estan los nombres que d_netfil.c usa. */
#ifndef N64_DIR_H
#define N64_DIR_H

#include <time.h>
#include <sys/types.h>

typedef struct n64_dir_s DIR;                       /* nunca se llega a abrir una */
struct dirent { char d_name[256]; };

#ifndef _SYS_UTIME_H                                /* la misma proteccion que la cabecera de libdragon (sys/utime.h) */
#define _SYS_UTIME_H
struct utimbuf { time_t actime; time_t modtime; };
#endif

DIR           *opendir(const char *name);
struct dirent *readdir(DIR *dir);
int            closedir(DIR *dir);
int            utime(const char *path, const struct utimbuf *times);

#endif
