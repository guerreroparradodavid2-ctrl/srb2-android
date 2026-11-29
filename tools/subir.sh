#!/usr/bin/env bash
# Sube los cambios a GitHub y espera al APK:  bash tools/subir.sh "mensaje"
cd "$(dirname "$0")/.." || exit 1
git add -A
git commit -q -m "${1:-cambio}" || echo "(no hay cambios nuevos)"
git push -q || exit 1
bash tools/bajar.sh
