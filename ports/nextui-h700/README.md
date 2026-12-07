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