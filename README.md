# Tweny2

Tweny2 is a C++17 engine for building 2D games on SDL2. It provides scenes, keyboard actions, texture caching, sprite animation, tilemaps, collision, and camera follow.

## Install build dependencies

You need CMake 3.16 or later, a C++17 compiler, and the SDL2 and SDL2_image development packages. On Debian or Ubuntu, install them with the following command. [Debian SDL2 packages](https://packages.debian.org/search?keywords=libsdl2)

```sh
sudo apt install build-essential cmake libsdl2-dev libsdl2-image-dev
```

On Windows, install the packages from an MSYS2 UCRT64 terminal. Add `-G Ninja` to the `cmake -S` commands below and run the executables in that terminal so they can find the SDL DLLs. [SDL2 package](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-SDL2) · [SDL2_image package](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-SDL2_image)

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_image
```

## Start a 2D game project

From the Tweny2 checkout, generate a starter project in a sibling directory, then build and run it.

```sh
cmake -DTWENY2_PROJECT_NAME=MyGame -DTWENY2_PROJECT_DIR=../MyGame -P tools/CreateProject.cmake
cmake -S ../MyGame -B ../MyGame/build
cmake --build ../MyGame/build
../MyGame/build/MyGame
```

Use `../MyGame/build/MyGame.exe` on Windows. The starter shows a rectangle that moves with **WASD**. Edit `../MyGame/main.cpp` to add your own scene behavior, controls, and drawing. The generated `CMakeLists.txt` links the game to `Tweny2::App`. If you move the engine checkout, reconfigure the game with `-DTWENY2_ROOT=/path/to/Tweny2`.

## Build the engine and run the sample

```sh
cmake -S . -B build
cmake --build build
./build/Tweny2
(cd build && ctest --output-on-failure)
```

Use `./build/Tweny2.exe` on Windows. In the sample, use **WASD** to move, walk through the east doorway to see the camera scroll, and press **Escape** to exit. CTest checks map loading, collision, and engine startup. The headless startup check skips when SDL cannot create an accelerated offscreen renderer.

Existing CMake projects can add Tweny2 with `add_subdirectory()` and link `Tweny2::App` for game executables or `Tweny2::Engine` for libraries. To build the engine on its own, configure the Tweny2 checkout with `-DTWENY2_BUILD_DEMO=OFF -DBUILD_TESTING=OFF`.
