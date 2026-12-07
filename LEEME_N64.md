# SRB2 para Nintendo 64 (motor real de la Demo 4.1)

El mismo motor (Doom Legacy 1.30 + SRB2) que ya funciona en el PC y en la APK, compilado para la N64 con
[libdragon](https://github.com/DragonMinded/libdragon). Solo usa la CPU (pantalla, mando y lectura del cartucho):
**sin RSP ni RDP** y **sin Expansion Pak** (se cuenta con 4 MB de RAM aunque haya Expansion Pak).

## Como se obtiene la ROM (todo desde Termux)

```
cd ~/srb2 && unzip -oq "$(ls -t ~/storage/downloads/srb2_parche5*.zip | head -1)" && bash tools/subir_n64.sh "N64 parche 5"
```

1. `subir_n64.sh` sube el codigo a GitHub y espera a que `.github/workflows/n64.yml` compile el programa (8-12 min).
   Si la compilacion falla, el flujo de GitHub escribe TODOS los errores de una vez (no solo el primero).
2. `bajar_n64.sh` baja `srb2.z64` (solo el programa) y llama a `montar_rom_n64.sh`.
3. `montar_rom_n64.sh` rellena el programa con ceros hasta 4 MB y le pega detras `Srb2.srb` (el juego, que no esta en el
   repositorio). Resultado: `Descargas/SRB2_N64_<commit>.z64`, la ROM que se prueba en ares o se copia a la flashcart.
   Busca `Srb2.srb` en Descargas (o en cualquier carpeta del movil, hasta 4 niveles).

Tambien deja en Descargas `srb2_n64_tamano_<commit>.txt` (cuanto ocupa cada parte en RAM) y, si la compilacion falla,
`srb2_n64_error_<commit>.txt`. Esos dos archivos son lo que hay que enviar si algo no funciona.

## Formato de la ROM

```
0x000000  programa (srb2.z64: cabecera N64 + libdragon + motor)     < 4 MB, relleno de ceros
0x400000  Srb2.srb entero (16 MB), sin tocar
```
El motor lo lee con DMA directo del cartucho (`platform/n64_rom.c`); no hay sistema de ficheros. Como la N64 es
big endian y el WAD little endian, el motor convierte al leer (macros `SHORT()`/`LONG()`, `engine/m_swap.h`).

## Mando

| N64 | Juego | Menus |
|---|---|---|
| Palanca / cruceta | mover y girar | moverse |
| A (o R) | saltar | Enter (aceptar) |
| B (o L) | girar / rodar | Escape (atras) |
| Z | lanzar anillo | |
| Start | menu | cerrar/atras |
| C izquierda / C derecha | desplazarse a los lados | |
| C arriba / C abajo | responder Si / No | |

## Estado y limites (primera version)

- **Sin sonido ni musica** todavia (el mezclador ya esta en el motor; falta sacarlo por el audio de la N64).
- Memoria: ver `srb2_n64_tamano_*.txt`. Los limites del motor se han bajado para la N64 (`Makefile.n64`: 8 jugadores, 16 suelos 3D,
  384 sprites visibles, tablas del render para 320x200). Comprobado en el PC (ASan/UBSan) en los mapas 1-21.
- Velocidad sin medir: el motor dibuja por software en 320x200 de 8 bits; si va lento hay margen para reducir la ventana de juego.
- Si algo falla al arrancar, sale un mensaje en pantalla (rojo = error del motor); si la consola se cuelga, la pantalla de
  excepcion de libdragon muestra los registros. En ares los mensajes del motor salen por el registro ISViewer.
- Los ajustes del menu no se guardan (no hay memoria de guardado todavia).
- Orden de bytes (la N64 es big endian y el WAD little endian): se ha comprobado en el PC con una version "big endian" del motor y un
  WAD con los bytes invertidos (`tools/cook_be.py`): en los niveles 1-3 y 6-21 dibuja exactamente los mismos fotogramas que la version
  normal (los niveles 4, 5 y 25 no se repiten ni con el mismo programa). Asi se encontraron y arreglaron las texturas de pared, los
  anchos/altos de imagenes, la imagen de fondo de la consola y las tablas de animacion de texturas.

## Archivos nuevos

`platform/n64_main.c` (arranque, pantalla, mando, errores), `platform/n64_rom.c/.h` (el WAD dentro de la ROM),
`Makefile.n64`, `.github/workflows/n64.yml`, `tools/{subir,bajar,montar_rom}_n64.sh`.
En el motor solo cambian unas lineas bajo `PORT_N64` (`d_main.c`, `w_wad.c`) y las "perillas" de memoria
(`doomdef.h`, `r_things.h`, `d_net.c`, `screen.h`); todo lo que se cambia esta anotado en `tools/patch_engine.py`.
