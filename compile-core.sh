#!/usr/bin/env bash
set -eu
export PATH=/ucrt64/bin:/usr/bin
cd work
tar xf make.zst usr/bin/make.exe
tar xf h.zst ucrt64
export PATH="$PWD/usr/bin:$PWD/ucrt64/bin:$PATH"
cd core
./configure --enable-video --with-openh264="$(cygpath -m ../ucrt64)" --disable-vpx --disable-ffmpeg --disable-sdl --disable-libwebrtc --disable-ssl --disable-pjsua2 >../cfg.log 2>&1
grep -q "OpenH264 usability... yes" ../cfg.log
make -j8 lib >../lib.log 2>&1
