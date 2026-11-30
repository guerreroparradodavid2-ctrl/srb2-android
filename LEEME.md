# SRB2 (Sonic Robo Blast 2, Demo 4.1) en Android, y despues en N64

Este es el **motor real de SRB2 Demo 4.1** (Doom Legacy 1.30 con los cambios de SRB2, licencia GPL v2),
no una demo hecha aparte. Solo se ha adaptado para compilar con compiladores modernos y se le ha puesto
una capa de plataforma propia.

## Carpetas
- `engine/`   codigo de SRB2 Demo 4.1 (parcheado; los parches estan en `tools/patch_engine.py`)
- `platform/` capa de plataforma: pantalla, reloj, teclas, ficheros (`port.h` es el contrato) y sonido
  (`snd_mixer.c`: mezclador de efectos + ordenes de musica, comun a todos los frontends)
- `android/`  app de Android (JNI + pantalla tactil)
- `tools/`    scripts (`subir.sh`, `bajar.sh`) y prueba en PC (`host_main.c`, `Makefile.host`)

## Datos del juego
No estan en el repositorio. La primera vez, la app pide el archivo **Srb2.srb** (el de la Demo 4 de la web
oficial de SRB2); lo copia a su memoria y no vuelve a preguntar. Desde que el APK se firma siempre con la
misma clave (`android/app/debug.keystore`) cada version nueva se instala ENCIMA de la anterior y el archivo se
conserva; solo hay que desinstalar una vez, al pasar de la primera version (firmada con otra clave) a esta.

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

## Sonido
- Efectos: `platform/snd_mixer.c` mezcla hasta 32 voces (volumen, panorama y tono como Doom) y Java los toca con
  un `AudioTrack` (`Audio.java` pide el audio a `Native.audio()`).
- Musica: los `D_*` del Srb2.srb son MIDI estandar. El motor deja el MIDI en `music_N.mid` y avisa con ordenes de
  texto (`Native.music()`); `MediaPlayer` los toca. Si el movil no sabe tocar MIDI, sale un aviso y el juego sigue.
- Pruebas en PC: `make -f Makefile.host test-mixer WAD=/ruta/Srb2.srb` (70 comprobaciones) y
  `HOST_AUDIO=sonido.wav` con `srb2_host` (graba el audio de una partida).

## Estado
- Funciona en PC con el Srb2.srb real (Greenflower Zone 1, HUD, saltar, menu, muelles, sonido).
- Android: funciona (probado en un Redmi A5). Arreglado el cierre al caer despues de un muelle
  (el fotograma de caida de Sonic no existia: ver `R_ClampSpriteFrame`).
- N64: siguiente fase (4 MB, sin Expansion Pak; efectos y musica habra que reducirlos).

## Licencia
GPL v2 (ver `COPYING`). SRB2 es obra de Sonic Team Junior; este port no esta afiliado a SEGA ni a STJr.
