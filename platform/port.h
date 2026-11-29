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

#endif
