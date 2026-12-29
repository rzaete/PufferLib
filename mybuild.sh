#!/bin/bash
set -e
cd "$(dirname "$0")"

ENV=""
NUM_STADIUMS=""
usage() {
    echo "usage: ./mybuild.sh [robocode|rcssfull|rcssemptynet] [num_stadiums]" >&2
    exit 1
}

for arg in "$@"; do
    case "$arg" in
        robocode|rcssfull|rcssemptynet)
            if [ -n "$ENV" ]; then usage; fi
            ENV="$arg"
            ;;
        *)
            if [[ "$arg" =~ ^[1-9][0-9]*$ ]]; then
                if [ -n "$NUM_STADIUMS" ]; then usage; fi
                NUM_STADIUMS="$arg"
            else
                usage
            fi
            ;;
    esac
done

ENV=${ENV:-rcssfull}
NUM_STADIUMS=${NUM_STADIUMS:-1}

EXTRA_I=()
FLASH_I=(-I/home/babaeti2/rcss_flash/src -I/mnt/d/projects/myutils)
if [ "$ENV" != "robocode" ]; then
    EXTRA_I+=(-Iocean/rcsscommon "${FLASH_I[@]}")
fi
SIMD=()
if [ "$(uname -m)" = "x86_64" ]; then
    SIMD=(-mavx2 -mfma)
fi

echo "building field_setups"
clang -O2 "${SIMD[@]}" -Wno-unused-function \
    -I. -Isrc -Ivendor -Iocean/rcsscommon "${FLASH_I[@]}" \
    -Iraylib-5.5_linux_amd64/include \
    -DPLATFORM_DESKTOP \
    -D_GNU_SOURCE \
    ocean/rcsscommon/rcss_tools/field_setups.c -o field_setups\
    raylib-5.5_linux_amd64/lib/libraylib.a \
    -lm -ldl -lpthread -lrt -lX11

echo "building coldstart_$ENV"
clang -O2 "${SIMD[@]}" -Wno-unused-function \
    -I. -Isrc -Ivendor -Iocean/"$ENV" "${EXTRA_I[@]}" \
    -Iraylib-5.5_linux_amd64/include \
    -DPLATFORM_DESKTOP \
    -D_GNU_SOURCE \
    -DENV_HEADER=\"ocean/$ENV/$ENV.h\" \
    -DPUFFER_ENV_NAME=\"$ENV\" \
    -DPUFFER_${ENV^^} \
    mytools/coldstart.c -o mytools/coldstart_"$ENV" \
    raylib-5.5_linux_amd64/lib/libraylib.a \
    -lGL -lm -lpthread -ldl

echo "building rcssmatch (NUM_STADIUMS=$NUM_STADIUMS)"
clang -O2 "${SIMD[@]}" -Wno-unused-function \
    -I. -Isrc -Ivendor -Iocean/rcsscommon "${FLASH_I[@]}" \
    -Iraylib-5.5_linux_amd64/include \
    -DPLATFORM_DESKTOP -pthread \
    -DNUM_STADIUMS="$NUM_STADIUMS" \
    -D_GNU_SOURCE \
    ocean/rcsscommon/rcss_tools/rcssmatch.c -o rcssmatch \
    raylib-5.5_linux_amd64/lib/libraylib.a \
    -lGL -lm -lpthread -ldl

echo "Built: field_setups, rcssmatch, and mytools/coldstart_$ENV"
