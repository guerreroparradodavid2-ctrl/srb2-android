# SRB2 (Sonic Robo Blast 2, Demo 4.1) en Android, y despues en N64

Este es el **motor real de SRB2 Demo 4.1** (Doom Legacy 1.30 con los cambios de SRB2, licencia GPL v2),
no una demo hecha aparte. Solo se ha adaptado para compilar con compiladores modernos y se le ha puesto
una capa de plataforma propia.

## Carpetas
- `engine/`   codigo de SRB2 Demo 4.1 (parcheado; los parches estan en `tools/patch_engine.py`)
- `platform/` capa de plataforma: pantalla, reloj, teclas, ficheros (`port.h` es el contrato)
- `android/`  app de Android (JNI + pantalla tactil)
- `tools/`    scripts (`subir.sh`, `bajar.sh`) y prueba en PC (`host_main.c`, `Makefile.host`)

## Datos del juego
No estan en el repositorio. La primera vez, la app pide el archivo **Srb2.srb** (el de la Demo 4 de la web
oficial de SRB2); lo copia a su memoria y no vuelve a preguntar.

## Compilar desde el movil (Termux)
Primera vez (crea el repositorio y espera al APK):

    mkdir -p ~/srb2 && cd ~/srb2 && unzip -oq "$(ls -t ~/storage/downloads/srb2_repo*.zip | head -1)" && git init -q && git add -A && git commit -qm "SRB2 Demo 4.1 para Android" && gh repo create srb2-android --public --source=. --remote=origin --push && bash tools/bajar.sh

Siguientes veces (despues de cambiar algo):

    cd ~/srb2 && bash tools/subir.sh "mensaje"

El APK queda en `Descargas/srb2_<codigo>.apk`.

## Controles tactiles
- Joystick: toca y arrastra en la mitad izquierda (arriba = avanzar, izquierda/derecha = girar, abajo = retroceder)
- SALTO, GIRO, ANILLO: botones de la derecha
- MENU = Esc (tambien el boton Atras del movil), OK = Enter, Y / N para las preguntas del juego

## Estado
- Funciona en PC con el Srb2.srb real (Greenflower Zone 1, HUD, saltar, menu).
- Android: escrito y revisado; el primer build real es el de GitHub.
- Sin sonido todavia. N64: siguiente fase (4 MB, sin Expansion Pak).

## Licencia
GPL v2 (ver `COPYING`). SRB2 es obra de Sonic Team Junior; este port no esta afiliado a SEGA ni a STJr.
