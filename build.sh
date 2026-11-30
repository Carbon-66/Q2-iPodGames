#!/bin/sh
# Builds q2-ipodgames for the Shanling Q2 (Ingenic X2000, MIPS32r2 little-endian, glibc 2.28, o32 with
# FR=1 and NaN2008, as Q2 Pod's own helpers and the other card games are built) and lays out the
# card folder.
#
#   ./build.sh            -> build/q2-ipodgames and dist/.ipodgames/ (copy .ipodgames to the card's root)
#
# Needs clang, ld.lld and python3 with Pillow, no MIPS sysroot: sysroot/include declares what the
# store uses, and the stub libraries made by sysroot/stubs/gen.py carry the real sonames and symbol
# versions, so on the Q2 the rootfs's own libc, libpthread and libdl are what run (and its libcurl,
# opened at run time). rt/ is glibc's crt1 and libgcc's 64-bit division. _IO_stdin_used is
# exported because glibc looks it up in the program.
#
# The type is baked from Liberation Sans (tools/font.py, LIBERATION_DIR), the tab icons from
# tools/art.py. cacert.pem is Mozilla's roots (CACERT, by default Python's certifi bundle), for
# checking GitHub's certificates.
set -e
cd "$(dirname "$0")"

TARGET="--target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008"
# -G0: no $gp-relative small data. glibc calls main with its own $gp (libc is PIC), so a
# gp-relative global in our non-PIC code would land in libc's memory.
COMMON="$TARGET -mabicalls -fno-pic -G0 -O2 -fno-strict-aliasing -ffunction-sections -fdata-sections \
        -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-math-errno"
STRICT="-Wall -Wextra -Wno-unused-parameter -Werror"

rm -rf build/obj
mkdir -p build/obj
python3 sysroot/stubs/gen.py build/stubs
python3 tools/font.py build/font_data.c
python3 tools/art.py build/art_data.c
for src in src/*.c build/font_data.c build/art_data.c; do
    clang $COMMON -nostdlibinc -isystem sysroot/include -Isrc $STRICT -c "$src" -o build/obj/$(basename "$src" .c).o
done
for src in rt/*.c; do
    clang $COMMON -nostdlibinc -isystem sysroot/include -w -c "$src" -o build/obj/rt_$(basename "$src" .c).o
done

ld.lld -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 \
    --image-base=0x400000 -z noexecstack --gc-sections --hash-style=sysv --build-id=none -s \
    --export-dynamic-symbol=_IO_stdin_used \
    --as-needed build/obj/*.o build/stubs/libpthread.so.0 build/stubs/libdl.so.2 build/stubs/libc.so.6 \
    -o build/q2-ipodgames

CACERT=${CACERT:-$(python3 -c 'import certifi; print(certifi.where())')}
rm -rf dist
mkdir -p dist/.ipodgames
cp build/q2-ipodgames dist/.ipodgames/q2-ipodgames
cp card/q2app card/icon.png card/icon-40.png catalog.txt dist/.ipodgames/
cp card/README.txt dist/.ipodgames/README.txt
# icons of catalogue games, so their tiles show before the store has been online once
mkdir -p dist/.ipodgames/cache && cp card/cache/*.png dist/.ipodgames/cache/
cp "$CACERT" dist/.ipodgames/cacert.pem
echo "built: build/q2-ipodgames ($(wc -c < build/q2-ipodgames) bytes), card folder: dist/.ipodgames"
