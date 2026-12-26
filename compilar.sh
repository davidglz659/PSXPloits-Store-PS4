#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [ -z "${OO_PS4_TOOLCHAIN:-}" ]; then
  candidate="$HOME/proyectos/psbox-cloud-gaming-v1.8.0/ps4-toolchain"
  if [ -f "$candidate/link.x" ]; then export OO_PS4_TOOLCHAIN="$candidate"; fi
fi
if [ -z "${OO_PS4_TOOLCHAIN:-}" ]; then
  echo 'Define OO_PS4_TOOLCHAIN con la ruta del OpenOrbis SDK completo (v0.5.4 probado por el proyecto base).' >&2; exit 1
fi
sdk="$OO_PS4_TOOLCHAIN"
platform=linux; [[ "$(uname -s)" == Darwin ]] && platform=macos
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
# Prefer the working modern package builder if PS4-Kit/Pacbrew is present.
if [ -z "${PKGTOOL:-}" ]; then
  if [ -x "$HOME/ps4kit-build/tools/pkgtool-fixed/PkgTool.Core" ] && [ -x "$HOME/ps4kit-build/tools/dotnet/dotnet" ]; then
    export DOTNET_ROOT="$HOME/ps4kit-build/tools/dotnet"
    export PKGTOOL="$HOME/ps4kit-build/tools/pkgtool-fixed/PkgTool.Core"
  elif [ -x "/opt/pacbrew/ps4/openorbis/bin/$platform/PkgTool.Core" ]; then
    export PKGTOOL="/opt/pacbrew/ps4/openorbis/bin/$platform/PkgTool.Core"
  else
    export PKGTOOL="$sdk/bin/$platform/PkgTool.Core"
  fi
fi
missing=()
[[ -x "$PKGTOOL" ]] || missing+=("$PKGTOOL")
for f in link.x lib/crt1.o include/SDL2/SDL.h "bin/$platform/create-fself" "bin/$platform/create-gp4" src/modules/right.sprx src/modules/libc.prx src/modules/libSceFios2.prx; do
  [[ -f "$sdk/$f" ]] || missing+=("$sdk/$f")
done
for c in clang clang++ ld.lld make python3; do command -v "$c" >/dev/null || missing+=("comando: $c"); done
if (( ${#missing[@]} )); then printf 'Faltan requisitos:\n'; printf ' - %s\n' "${missing[@]}"; exit 1; fi
make host-tests
# Build all in a single source tree to avoid stale metadata or toolchain objects.
make -j"${JOBS:-4}" all
mkdir -p out
version=$(sed -n "s/^VERSION[[:space:]]*:= *//p" Makefile)
cp "PSXPloits-Store-v${version}.pkg" out/
echo "PKG generado: $(pwd)/out/PSXPloits-Store-v${version}.pkg"
