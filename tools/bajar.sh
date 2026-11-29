#!/usr/bin/env bash
# Espera al build de GitHub del ultimo commit y baja el APK a Descargas (~/storage/downloads).
cd "$(dirname "$0")/.." || exit 1
SHA=$(git rev-parse HEAD)
SHORT=${SHA:0:7}
echo "Buscando el build de GitHub del commit $SHORT ..."
ID=""
for i in $(seq 1 36); do
  ID=$(gh run list --limit 20 --json databaseId,headSha --jq "[.[]|select(.headSha==\"$SHA\")][0].databaseId" 2>/dev/null)
  if [ -n "$ID" ] && [ "$ID" != "null" ]; then break; fi
  ID=""
  sleep 5
done
if [ -z "$ID" ]; then
  echo "No encuentro la ejecucion en GitHub. Mira la pestana Actions del repositorio."
  exit 1
fi
echo "Ejecucion $ID: compilando en GitHub (tarda unos 6-10 minutos). Cada punto = 20 s"
while :; do
  ST=$(gh run view "$ID" --json status,conclusion --jq '.status + " " + .conclusion' 2>/dev/null)
  case "$ST" in completed*) break ;; esac
  printf '.'
  sleep 20
done
echo
if [ "$ST" = "completed success" ]; then
  D=$(mktemp -d)
  if gh run download "$ID" -n SRB2_APK -D "$D"; then
    mkdir -p ~/storage/downloads
    cp "$D"/app-debug.apk ~/storage/downloads/srb2_$SHORT.apk &&
      echo "LISTO: Descargas/srb2_$SHORT.apk  (abrelo desde Archivos para instalarlo)"
  fi
else
  echo "El build ha FALLADO ($ST). Resumen del error (mandame una captura o el archivo):"
  mkdir -p ~/storage/downloads
  gh run view "$ID" --log-failed 2>&1 | sed -E 's/^[^\t]*\t[^\t]*\t[0-9T:.Z-]+ ?//' | cut -c1-220 > ~/storage/downloads/srb2_error_$SHORT.txt
  echo "(registro completo guardado en Descargas/srb2_error_$SHORT.txt)"
  echo "----- lineas con errores:"
  grep -n -i -E "error:|FAILED|What went wrong|undefined|fatal|No such file|Execution failed|not found|cannot" ~/storage/downloads/srb2_error_$SHORT.txt | head -25
  echo "----- final del registro:"
  tail -12 ~/storage/downloads/srb2_error_$SHORT.txt
fi
