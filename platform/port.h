/* port.h - contrato entre el motor de SRB2 y cada "frontend" (PC de pruebas, Android, N64).
 *
 * El motor (carpeta engine/) y la capa de plataforma (platform/i_port.c) son comunes.
 * Cada frontend solo implementa las funciones marcadas "LAS PONE EL FRONTEND". */
#ifndef PORT_H
#define PORT_H

#include <stdint.h>

/* ---- LAS PONE EL FRONTEND ------------------------------------------------ */

/* Un fotograma terminado: pantalla de 8 bits (indices) + paleta 0xAARRGGBB de 256 entradas. */
void port_present(const uint8_t *fb, int w, int h, const uint32_t *pal);

/* Milisegundos desde un origen cualquiera (monotono). */
uint32_t port_ms(void);

/* Error fatal / salida limpia: el frontend decide como terminar (en Android: avisar y cerrar). */
void port_fatal(const char *msg);
void port_exit(int code);

/* Escribe una linea de registro (consola del motor). */
void port_log(const char *line);

/* ---- LAS PONE LA CAPA DE PLATAFORMA (platform/i_port.c) ------------------- */

/* Tecla del motor (codigos de engine/keys.h, p. ej. KEY_UPARROW) pulsada o soltada.
 * Se puede llamar desde cualquier hilo. */
void port_key(int down, int engine_key);

/* Arranca el motor y entra en el bucle de juego. Solo vuelve si algo sale mal. */
int port_run(int argc, char **argv);

/* Ajustes que se pueden cambiar antes de port_run (memoria de la "zona" del motor, en MB). */
void port_set_zone_mb(int mb);

/* Igual, pero en KB (la N64 solo tiene 4 MB y cada KB cuenta). Si es > 0 manda sobre port_set_zone_mb. */
void port_set_zone_kb(int kb);

/* 1 si hay un menu del motor abierto (la N64 usa A como Enter en los menus y como saltar en el juego). */
int port_menu_active(void);

/* ---- SOLO N64 (-DPORT_N64) ------------------------------------------------ */

/* Lo implementa el frontend de la N64 (platform/n64_main.c): lee el mando y llama a port_key().
 * I_GetEvent lo llama una vez por pasada del bucle del motor. */
void port_poll(void);

/* ---- SONIDO (platform/snd_mixer.c) ---------------------------------------- */

/* Frecuencia de salida del mezclador (PCM de 16 bits, estereo: izq, der, izq, der...). */
#define PORT_AUDIO_RATE 44100

/* Rellena "out" con "frames" fotogramas de efectos de sonido ya mezclados. Lo llama el hilo de audio
 * del frontend (Android: el que alimenta AudioTrack). Escribe silencio si no suena nada. */
int port_audio_mix(short *out, int frames);

/* Siguiente orden de musica pendiente para el frontend (texto): "P N L" tocar music_N.mid (L=1 en
 * bucle), "S" parar, "A" pausa, "R" seguir, "V v" volumen 0..31. Devuelve 1 si habia una. */
int port_music_poll(char *cmd, int n);

#endif
