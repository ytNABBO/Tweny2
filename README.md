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

## Edit a tilemap

Build the Tweny2 checkout and launch `./build/Tweny2Editor`. Choose **New** or **Open**, then enter the map path, tileset image path, and square tile size in pixels. You can type or paste paths, or drop files into the focused path field. **New** also takes the map width and height in tiles. **Save As** writes a copy and makes it the active map. The editor asks before switching away from unsaved edits or replacing an existing file.

You can also pass paths and settings at launch. Use `--new` with the map width and height in tiles to start with an empty map. Saving a new file requires a destination filesystem with hard-link support.

```sh
./build/Tweny2Editor map.csv assets/tileset.png 32 --new 40 24
./build/Tweny2Editor map.csv assets/tileset.png 32
```

Use `./build/Tweny2Editor.exe` on Windows. Select a tile in the palette, then use **left drag** to paint and **right drag** to erase. **Middle drag** or **Space+left drag** pans. The **mouse wheel** zooms over the map and scrolls over the palette. Use **Ctrl+N** for New, **Ctrl+O** for Open, **Ctrl+S** to save, and **Ctrl+Shift+S** for Save As. **Ctrl+Z** undoes a stroke and **Ctrl+Y** redoes it. **F** fits the map to the canvas and **G** toggles the grid.

Map files use the same CSV format as `Tilemap::load()`. Pass the same tile size and tileset column count when loading the map in your game. By default, the editor uses every full tile column in the image. Use `--tileset-columns COUNT` to use a narrower atlas layout. Tile ID 0 is empty and other IDs run left to right across the atlas, starting at 1.

Use **Play** or **F5** to test the current map, including unsaved edits. Move with **WASD** or the arrow keys. Press **Escape** or **F5** to return to editing. Move the pointer over a walkable tile before pressing **F5** to start there.

Select a tile in the palette and use **Solid** to toggle whether it blocks movement in Play mode. The preview starts with tile ID 2 solid each time you open or create a map. CSV files store tile IDs. Use `Tilemap::setSolidTiles()` in your game to configure its collision IDs.

## Build the engine and run the sample

```sh
cmake -S . -B build
cmake --build build
./build/Tweny2
(cd build && ctest --output-on-failure)
```

Use `./build/Tweny2.exe` on Windows. In the sample, use **WASD** to move, walk through the east doorway to see the camera scroll, and press **Escape** to exit. CTest checks map loading, collision, and engine startup. The headless startup check skips when SDL cannot create an accelerated offscreen renderer.

Existing CMake projects can add Tweny2 with `add_subdirectory()` and link `Tweny2::App` for game executables or `Tweny2::Engine` for libraries. To build the engine on its own, configure the Tweny2 checkout with `-DTWENY2_BUILD_DEMO=OFF -DTWENY2_BUILD_EDITOR=OFF -DBUILD_TESTING=OFF`.
