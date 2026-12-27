#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
url="${1:-}"
if [ -z "$url" ]; then read -r -p "Endpoint HTTPS de WordPress (Enter = URL oficial): " url; fi
if [ -z "$url" ]; then url="https://www.psxploits.com/wp-json/psxploits-store/v1/catalog"; fi
if [[ ! "$url" =~ ^https://[^[:space:]\#]+$ ]]; then
  echo "El endpoint debe ser HTTPS y no contener espacios ni fragmentos." >&2; exit 1
fi
printf '%s\n' "$url" > assets/store-url.txt
echo "Configuración guardada. Ejecuta bash compilar.sh."
