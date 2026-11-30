#!/bin/sh
# Host tests for q2-ipodgames (x86-64 Linux, clang, python3 with Pillow, the host's libcurl): the
# real store on fbshim.so's fake /dev/fb0, a GitHub made of files, test/fakegame as the games.
# VX_ICON and CD_ICON are two card icons to use (any 52 px PNGs).
set -e
cd "$(dirname "$0")/.."
VX_ICON=${VX_ICON:-card/icon.png} CD_ICON=${CD_ICON:-card/icon-40.png}
export VX_ICON CD_ICON
./test/hostbuild.sh
rm -rf test/out && mkdir -p test/out
python3 -I test/drive.py build/host test/out
for f in test/out/*.raw; do python3 -I test/view.py "$f" "${f%.raw}.png"; done
