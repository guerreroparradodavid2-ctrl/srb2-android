#!/usr/bin/env bash
# Junta el PROGRAMA de la N64 (srb2.z64, lo compila GitHub) con el JUEGO (Srb2.srb) en una sola ROM.
#   bash tools/montar_rom_n64.sh [srb2.z64] [Srb2.srb] [salida.z64]
# ROM final = programa relleno con ceros hasta 4 MB + Srb2.srb tal cual (el motor lo lee con DMA del cartucho,
# desde el byte 0x400000; ver platform/n64_rom.h). Se deja una copia en Descargas (~/storage/downloads).
PROG=${1:-srb2.z64}
WAD=$2
OUT=${3:-SRB2_N64.z64}

if [ -z "$WAD" ]; then
  for f in ~/storage/downloads/Srb2.srb ~/storage/downloads/srb2.srb ~/srb2/Srb2.srb ~/srb2/srb2.srb ~/Srb2.srb; do
    [ -f "$f" ] && WAD=$f && break
  done
fi
if [ -z "$WAD" ]; then   # busca en el almacenamiento del movil (Descargas, Documents...)
  WAD=$(find ~/storage/shared -maxdepth 4 -iname 'srb2.srb' 2>/dev/null | head -1)
fi
[ -f "$PROG" ] || { echo "No encuentro el programa $PROG"; exit 1; }
if [ -z "$WAD" ] || [ ! -f "$WAD" ]; then
  echo "No encuentro Srb2.srb. Copialo a Descargas (el archivo de la Demo 4 de SRB2) y repite."
  exit 1
fi
case "$(head -c 4 "$WAD")" in IWAD|PWAD) ;; *) echo "$WAD no parece un WAD (no empieza por IWAD/PWAD)"; exit 1 ;; esac

SZ=$(stat -c %s "$PROG")
if [ "$SZ" -gt 4194304 ]; then
  echo "El programa ocupa $SZ bytes y no cabe en los 4 MB que se reservan antes del juego."
  exit 1
fi
cp "$PROG" "$OUT" && truncate -s 4194304 "$OUT" && cat "$WAD" >> "$OUT" || exit 1
echo "ROM montada: $OUT ($(stat -c %s "$OUT") bytes; programa $SZ + juego $(stat -c %s "$WAD"))"
mkdir -p ~/storage/downloads
case "$OUT" in
  "$HOME"/storage/downloads/*) ;;
  *) cp "$OUT" ~/storage/downloads/ && echo "Copiada a Descargas: $(basename "$OUT")" ;;
esac
