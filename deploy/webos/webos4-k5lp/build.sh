#!/bin/bash
# build.sh <output folder> : builds libsslocks.so with the webOS SDK compiler (set CC to use another one)
set -euo pipefail
OUT=$(realpath -m "${1:?output folder}"); mkdir -p "$OUT"; cd "$(dirname "$0")/libsslocks"; T=$(mktemp -d); trap 'rm -r "$T"' EXIT
CC=${CC:-/opt/arm-webos-linux-gnueabi_sdk-buildroot/bin/arm-webos-linux-gnueabi-gcc}
"$CC" -shared -fPIC -Wl,-soname,libcrypto.so.1.0.0 -o "$T/libcrypto.so.1.0.0" libcrypto_stub.c   # link-time stand-in for the TV's own library
"$CC" -O2 -Wall -std=gnu99 -shared -fPIC -s -Wl,-soname,libsslocks.so -o "$OUT/libsslocks.so" locks.c ndl.c "$T/libcrypto.so.1.0.0" -ldl -lpthread -lrt -Wl,-z,defs
