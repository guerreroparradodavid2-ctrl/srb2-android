#!/usr/bin/env bash
# Espera al build N64 de GitHub del ultimo commit, baja srb2.z64 y monta la ROM con Srb2.srb en Descargas.
cd "$(dirname "$0")/.." || exit 1
SHA=$(git rev-parse HEAD)
SHORT=${SHA:0:7}
echo "Buscando el build N64 de GitHub del commit $SHORT ..."
ID=""
for i in $(seq 1 36); do
  ID=$(gh run list --workflow n64.yml --limit 20 --json databaseId,headSha --jq "[.[]|select(.headSha==\"$SHA\")][0].databaseId" 2>/dev/null)
  if [ -n "$ID" ] && [ "$ID" != "null" ]; then break; fi
  ID=""
  sleep 5
done
if [ -z "$ID" ]; then
  echo "No encuentro la ejecucion N64 en GitHub. Mira la pestana Actions del repositorio."
  exit 1
fi
echo "Ejecucion $ID: compilando la N64 en GitHub (tarda unos 8-12 minutos). Cada punto = 20 s"
while :; do
  ST=$(gh run view "$ID" --json status,conclusion --jq '.status + " " + .conclusion' 2>/dev/null)
  case "$ST" in completed*) break ;; esac
  printf '.'
  sleep 20
done
echo
mkdir -p ~/storage/downloads
if [ "$ST" = "completed success" ]; then
  D=$(mktemp -d)
  if gh run download "$ID" -n SRB2_N64 -D "$D"; then
    cp "$D"/tamano.txt ~/storage/downloads/srb2_n64_tamano_$SHORT.txt 2>/dev/null
    bash tools/montar_rom_n64.sh "$D/srb2.z64" "" ~/storage/downloads/SRB2_N64_$SHORT.z64 &&
      echo "LISTO: Descargas/SRB2_N64_$SHORT.z64  (pruebala en ares; sin Expansion Pak)"
  fi
else
  echo "El build N64 ha FALLADO ($ST). Resumen del error:"
  gh run view "$ID" --log-failed 2>&1 | sed -E 's/^[^\t]*\t[^\t]*\t[0-9T:.Z-]+ ?//' | cut -c1-220 > ~/storage/downloads/srb2_n64_error_$SHORT.txt
  echo "(registro completo guardado en Descargas/srb2_n64_error_$SHORT.txt)"
  echo "----- lineas con errores:"
  grep -n -i -E "error|FAILED|undefined|multiple definition|fatal|No such file|not found|cannot|overflow" ~/storage/downloads/srb2_n64_error_$SHORT.txt | head -25
  echo "----- final del registro:"
  tail -12 ~/storage/downloads/srb2_n64_error_$SHORT.txt
fi
