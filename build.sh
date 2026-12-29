#!/bin/sh
# Linux or WSL: apt install g++-mingw-w64-i686-posix libopenxr-dev, then run this in the repository folder.
mkdir -p inc && ln -sfn /usr/include/openxr inc/openxr
i686-w64-mingw32-g++-posix -std=gnu++17 -O2 -msse2 -mfpmath=sse -mstackrealign -D_USE_MATH_DEFINES -D_WIN32_WINNT=0x0601 -w -idirafter inc -static -shared -Wl,--kill-at -s -o d3d9.dll src/*.cpp -lgdi32 -luuid -ladvapi32
