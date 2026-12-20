# Butterscotch for NextUI H700

This is a port for ARM/AArch64 H700 devices running NextUI. I made this because
I wanted to run Deltarune on my Anbernic RG SP.

## Package layout

```text
Emus/
  h700/
    GMS.pak/
      launch.sh
      butterscotch
      gamecontrollerdb.txt
      lib/
Roms/
  GameMaker Studio (GMS)/
    <game files>
```

## Build the package

Configure and build inside the official H700 toolchain container with CMake,
then package it with the NextUI target:

```sh
docker run --rm -v "$PWD:/src" ghcr.io/loveretro/h700-toolchain:latest \
  sh -lc 'cd /src && cmake -S . -B build-nextui-h700-gles2 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBACKEND=sdl2 \
  -DNEXTUI_H700=ON \
  -DCMAKE_TOOLCHAIN_FILE=/opt/aarch64-nextui-linux-gnu/Toolchain.cmake &&
  cmake --build build-nextui-h700-gles2 &&
  cmake --build build-nextui-h700-gles2 --target nextui-h700-package'
```

This creates `ports/nextui-h700/butterscotch-nextui-h700.zip`.

## Add FFmpeg video support

Video support requires FFmpeg to be cross-built for AArch64 in the same
H700 toolchain before configuring Butterscotch.

From the repository root, start Docker Desktop or another Docker-compatible
runtime, then run:

```sh
docker pull ghcr.io/loveretro/h700-toolchain:latest

rm -rf vendor/FFmpeg vendor/ffmpeg-h700-prefix
git clone --depth 1 --branch n9.0.2 \
  https://github.com/FFmpeg/FFmpeg.git vendor/FFmpeg

docker run --rm -v "$PWD:/src" ghcr.io/loveretro/h700-toolchain:latest \
  sh -lc '
    set -e
    cd /src/vendor/FFmpeg
    ./configure \
      --prefix=/src/vendor/ffmpeg-h700-prefix \
      --enable-shared --disable-static --disable-doc --disable-programs \
      --disable-x86asm --disable-autodetect --arch=aarch64 \
      --cpu=cortex-a53 --target-os=linux --enable-cross-compile \
      --cross-prefix=aarch64-nextui-linux-gnu- --enable-pic \
      --enable-pthreads --enable-neon --disable-debug --disable-sdl2 \
      --disable-avfilter --disable-devices --disable-network \
      --enable-swscale --enable-swresample
    make -j$(nproc)
    make install
  '
```

Configure and build Butterscotch with `VIDEO_BACKEND=ffmpeg` and the
`vendor/ffmpeg-h700-prefix` pkg-config directory:

```sh
docker run --rm -v "$PWD:/src" ghcr.io/loveretro/h700-toolchain:latest \
  sh -lc '
    set -e
    cd /src
    export FFMPEG_PREFIX=/src/vendor/ffmpeg-h700-prefix
    export PKG_CONFIG_PATH="$FFMPEG_PREFIX/lib/pkgconfig:/opt/nextui/lib/pkgconfig:/opt/aarch64-nextui-linux-gnu/aarch64-nextui-linux-gnu/libc/usr/lib/pkgconfig"
    export PKG_CONFIG_LIBDIR="$FFMPEG_PREFIX/lib/pkgconfig:/opt/nextui/lib/pkgconfig:/opt/aarch64-nextui-linux-gnu/aarch64-nextui-linux-gnu/libc/usr/lib/pkgconfig"
    unset PKG_CONFIG_SYSROOT_DIR
    cmake -S . -B build-nextui-h700-gles2 -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=/opt/aarch64-nextui-linux-gnu/Toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DBACKEND=sdl2 \
      -DNEXTUI_H700=ON \
      -DVIDEO_BACKEND=ffmpeg \
      -DENABLE_MODERN_GL=ON \
      -DENABLE_LEGACY_GL=ON \
      -DENABLE_FMOD=ON \
      -DENABLE_PHYSICS=ON \
      -DCMAKE_PREFIX_PATH="$FFMPEG_PREFIX;/opt/nextui" \
      -DCMAKE_C_FLAGS="-mcpu=cortex-a53"
    cmake --build build-nextui-h700-gles2 -j$(nproc)
    cmake --build build-nextui-h700-gles2 --target nextui-h700-package
  '
```

The CMake package target copies the AArch64 FFmpeg shared libraries into:

```text
Emus/h700/GMS.pak/lib/
```

## Install

Extract the zip and copy `Emus` and `Roms` to the SD card root. Then place
each exported game in `Roms/GameMaker Studio (GMS)`. The folder should contain
`data.win` or `assets/game.unx` and the game assets.

Saves are stored at:

```text
Saves/GMS/
```

The folder structure below `Roms/GameMaker Studio (GMS)/` is mirrored into
the saves folder. For example:

```text
Roms/GameMaker Studio (GMS)/GameTitle/data.win
Saves/GMS/GameTitle/
```

Logs are written to:

```text
.userdata/h700/logs/GMS.txt
```