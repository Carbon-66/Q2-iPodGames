#!/bin/sh
# host build of the store (x86-64 Linux), for the tests: the host's libcurl stands in for the Q2's
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
python3 tools/font.py build/font_data.c
python3 tools/art.py build/art_data.c
clang -O1 -g -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Werror -Isrc -pthread src/*.c build/font_data.c build/art_data.c -o build/host/q2-ipodgames -ldl
clang -shared -fPIC -O1 -w test/fbshim.c -o build/host/fbshim.so -ldl
clang -O1 -Wall -Werror test/fakegame.c -o build/host/fakegame
