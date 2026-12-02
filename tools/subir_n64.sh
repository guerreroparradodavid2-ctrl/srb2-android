#!/usr/bin/env bash
# Sube los cambios a GitHub y espera a la ROM de la N64:  bash tools/subir_n64.sh "mensaje"
cd "$(dirname "$0")/.." || exit 1
git add -A
git commit -q -m "${1:-cambio}" || echo "(no hay cambios nuevos)"
git push -q || exit 1
bash tools/bajar_n64.sh
