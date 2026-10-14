#!/bin/bash
set -e
cd "$(dirname "$0")"

ENV=rcssfull
if [ $# -gt 0 ]; then
    case "$1" in
        robocode) ENV=robocode ;;
        rcssfull) ENV=rcssfull ;;
        rcssemptynet) ENV=rcssemptynet ;;
        *) echo "usage: ./mybuild.sh [robocode|rcssemptynet]" >&2; exit 1 ;;
    esac
fi

cc -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -DPLATFORM_DESKTOP -I. -Isrc -Ivendor -Iocean/rcsscommon -Iraylib-5.5_linux_amd64/include -Wno-unused-function ocean/rcsscommon/field_setups.c raylib-5.5_linux_amd64/lib/libraylib.a -lm -ldl -lpthread -lrt -lX11 -o field_setups

EXTRA_I=()
if [ "$ENV" != "robocode" ]; then
    EXTRA_I+=(-Iocean/rcsscommon)
fi
SIMD=()
if [ "$(uname -m)" = "x86_64" ]; then
    SIMD=(-mavx2 -mfma)
fi
clang -O2 "${SIMD[@]}" -Wno-unused-function \
    -I. -Isrc -Ivendor -Iocean/"$ENV" "${EXTRA_I[@]}" \
    -Iraylib-5.5_linux_amd64/include \
    -DPLATFORM_DESKTOP \
    -DENV_HEADER=\"ocean/$ENV/$ENV.h\" \
    -DPUFFER_ENV_NAME=\"$ENV\" \
    -DPUFFER_${ENV^^} \
    mytools/coldstart.c -o mytools/coldstart_"$ENV" \
    raylib-5.5_linux_amd64/lib/libraylib.a \
    -lGL -lm -lpthread -ldl

clang -O2 "${SIMD[@]}" -Wno-unused-function \
    -I. -Isrc -Ivendor -Iocean/rcssfull -Iocean/rcsscommon \
    -Iraylib-5.5_linux_amd64/include \
    -DPLATFORM_DESKTOP -pthread \
    ocean/rcsscommon/rcssmatch.c src/puffercpu.c -o rcssmatch \
    raylib-5.5_linux_amd64/lib/libraylib.a \
    -lGL -lm -lpthread -ldl
echo "Built: field_setups, rcssmatch, and mytools/coldstart_$ENV"
