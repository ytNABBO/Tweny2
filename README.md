# Tweny2

Tweny2 is a C++17 engine for building 2D games on SDL2. It provides 2D scene trees, keyboard actions, texture caching, sprite animation, tilemaps, collision, and camera follow.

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

Use `../MyGame/build/MyGame.exe` on Windows. The starter shows a player that moves with **WASD**. Its two rectangle nodes inherit their positions from the player node. Edit `../MyGame/main.cpp` to add your own scene behavior, controls, and drawing. The generated `CMakeLists.txt` links the game to `Tweny2::App`. If you move the engine checkout, reconfigure the game with `-DTWENY2_ROOT=/path/to/Tweny2`.

## Build a 2D scene in C++

Add nodes to a `Scene2D` root with `addChild<T>()`. Each parent owns its children and passes down its position, clockwise rotation in degrees, and uniform scale. Use `localTransform()` to edit the transform relative to the parent and `worldTransform()` to read the combined transform. `setViewOffset()` moves the viewport and `setViewScale()` changes its zoom. `worldBounds()` returns the world-space rectangle enclosing a node's visible drawable subtree.

You can add a `Sprite2D` with a texture from `AssetManager`. The sprite uses the full texture unless you select an atlas region with `setRegion()`. `setOrigin()` sets its pivot relative to the image's top-left corner. In your `Game` subclass after initialization, call `setScene()` to activate the tree.

```cpp
#include "core/Scene2D.h"
#include "graphics/Sprite2D.h"

// In your game's scene setup, after loading a texture into the asset cache.
auto scene = std::make_unique<Tweny2::Scene2D>(m_renderer.get());
auto& actor = scene->root().addChild<Tweny2::Node2D>();
actor.localTransform().position = {120.0f, 80.0f};
auto& sprite = actor.addChild<Tweny2::Sprite2D>(m_assets.getTexture("actor"));
sprite.setRegion(SDL_Rect{0, 0, 32, 32});
sprite.setOrigin({16.0f, 16.0f});
setScene(std::move(scene));
```

Subclass `Node2D` and override `onUpdate()` for behavior or `onDraw()` for custom rendering. Parents update and draw before their children, and siblings run in insertion order. A hidden node hides its descendants during rendering and they continue to update. Add or remove children between scene passes, for example in a `Scene2D::update()` override before calling the base method.

## Assemble a 2D scene in the editor

Build the Tweny2 checkout and launch `./build/Tweny2SceneEditor`. Open an existing `.tweny2scene` with **Open** or by passing the filename at launch. Use `Tweny2SceneEditor.exe` on Windows.

Select **Scene root** or the parent you want in the **Hierarchy**, then choose **+ Node** or **+ Sprite**. A node groups its children so they move, rotate, and scale together. For a sprite, choose an image path and optionally enter a pivot and an atlas region in the order X, Y, width, height. Relative image paths start at the current scene's directory, or the working directory for a new scene.

Click the arrow beside a branch in the **Hierarchy** to collapse or expand its rows. Collapsing a branch selects its root if a descendant was selected. Selecting a node on the canvas opens its ancestors and scrolls the hierarchy to its row. Each scene opens with its branches expanded.

Choose **Find** or press **Ctrl+F**, then type part of a node name. The hierarchy shows matching nodes and their ancestors, including matches inside collapsed branches. Click a result or press **Enter** to select the first match. Press **Escape** to close the search.

To animate a sprite, enter the first frame's atlas region, the **Frame count**, and **Seconds per frame**. The frame rectangles must be the same size, side by side from left to right. Clear both animation fields to use a static sprite. In the editor, press **Space** to pause or resume animation previews.

Choose **+ Map** or press **Ctrl+M** to add an existing `.tweny2map` under the selected parent. You can also drop the file into the editor. Relative paths work the same way as they do for sprites. The map's layers draw together from its top-left corner, which is the node's origin. Use **Edit Map** to change the reference. Paint tiles in `Tweny2Editor`, save the map there, then press **R** in the scene editor to reload the referenced assets while keeping your scene edits.

Click a sprite, a painted tile, or a linked scene's artwork in the canvas to select it. Drag the artwork to move the selected node or linked instance. When artwork overlaps, the frontmost item takes the click. Clicking empty canvas selects **Scene root**. You can also select a node in the hierarchy and drag its teal handle to move it, including groups with no artwork of their own.

**Edit Transform** changes the node name, local position, rotation, and scale. Use **Edit Sprite** to change the image, pivot, or region. **Hide** and **Show** toggle the selected node and its subtree.

Choose **Rotate** in the inspector or press **E** to show the rotation ring around the selected node's origin. Drag the ring to turn the branch. Hold **Shift** to rotate in 15° increments from its starting angle. Release the mouse to commit one undoable edit, or press **Escape** during the drag to cancel.

Choose **Scale** in the inspector or press **T**, then drag the square grip away from the node's origin to enlarge the entire branch or toward it to shrink. Scaling preserves the sign of the starting scale. Hold **Shift** for changes in 0.1 scale increments. Release to commit one undoable edit, or press **Escape** during the drag to cancel.

Scroll over the canvas to zoom around the pointer and middle-drag to pan. Press **F** to frame the selected branch, or select **Scene root** and press **F** to frame the whole visible scene. The zoom range is 12.5% to 800%. If a selected node has no visible content, **F** centers its origin at the current zoom. Press **Home** to reset pan and zoom.

Choose **Grid** or press **G** to show the world grid. The spacing button cycles through 8, 16, 24, 32, 48, and 64 pixels, starting at 16. Choose **Snap** or press **S** to align a node's origin to the nearest grid intersection as you drag. Snap works with the grid hidden, and zooming out shows fewer lines at the same world alignment.

With a node selected, use the **arrow keys** to move its branch one world pixel at a time. Hold **Shift** to move by the current grid spacing. Nudges follow the world axes at every zoom level. Holding an arrow key repeats the move as a single undoable edit. Press **Escape** before releasing the arrow to cancel the move.

Use **Up** and **Down** in the **Hierarchy** to change where a branch draws among its siblings. Branches lower in the list draw later, so you can put a map behind a sprite by moving the map up. Choose **Parent** and click another node or **Scene root** to move the selected branch there. The branch keeps its position, rotation, and scale on the canvas and goes after the new parent's existing children. Press **Escape** to cancel parent selection. You can also use **Alt+Up**, **Alt+Down**, and **Alt+P**.

Choose **Duplicate Branch** in the hierarchy or press **Ctrl+D** to copy the selected node and its descendants. The copy uses the same transforms and asset links, draws immediately after the source branch, and becomes selected. Drag the copy's teal handle to move the whole branch.

Choose **Copy** or press **Ctrl+C** to copy the selected branch. The editor keeps it as you open or create another scene in the same window. Select the destination parent or **Scene root**, then choose **Paste** or press **Ctrl+V**. The pasted branch keeps its local transforms and asset references, draws after the parent's existing children, and becomes selected. Each paste is one undoable edit.

Select a visible tilemap and choose **Play** or press **F5** to test movement through it in the assembled scene, including unsaved scene edits. The player starts at the map's `Player spawn` marker if it is walkable, or near the center on a walkable tile. Move with **WASD** or the arrow keys. The camera follows the player, and the selected map supplies the boundaries and solid layers. Press **Escape**, **F5**, or **Stop** to return to the editor view.

Choose **+ Scene** or press **Ctrl+I** to place a linked `.tweny2scene` under the selected parent. Transform and arrange each instance in the host scene. Use **Edit Scene** in the inspector to change its source path. To change the shared contents, open the source scene, edit and save it, then press **R** in the host editor to refresh the instances while keeping your host edits. Keep the source files with the project when you move it.

Select a node and choose **Save Branch** or press **Ctrl+E** to save that node and its children as a new `.tweny2scene`. The saved branch includes unsaved edits, uses the selected node as its origin, and keeps its children's local transforms and draw order. The editor stays on the host scene, and you can use **+ Scene** to place the saved branch. Enter a new filename. A relative destination starts at the host scene's directory, or the working directory for a new scene.

Press **Ctrl+S** to save, **Ctrl+Shift+S** to save a copy, **Ctrl+Z** to undo, and **Ctrl+Y** to redo. Use **Delete** or **-** in the hierarchy to remove the selected node and its descendants. The saved scene can be opened in the preview or instantiated by your game's code.

## Save and preview a 2D scene

Save the following as `player.tweny2scene` at the root of the Tweny2 checkout. The `Player` node positions the group. Its child displays the first 64 by 96 pixel frame of the sprite sheet, with the pivot at the center of the image.

```text
TWENY2_SCENE 1
node -1 "Player" 160 120 0 1 1
sprite 0 "Player image" 0 0 0 1 1 "assets/player_walk.png" 32 48 0 0 64 96
```

The first value after the node type is the parent index. Use `-1` for the scene root or the zero-based index of an earlier node record. Names are quoted and unique among siblings. The five values after the name are local X, local Y, clockwise rotation in degrees, uniform scale, and visibility (`1` or `0`). For a sprite, add a quoted texture path, the pivot X and Y in image pixels, and an optional X, Y, width, and height to crop an atlas region. Relative texture paths start at the scene file's directory. The format accepts blank lines and lines beginning with `#` after the header.

The `TWENY2_SCENE 2` format introduced `tilemap` records. They use the same parent, name, and transform fields, followed by a quoted path to the native map file. For example, `tilemap -1 "Level" 0 0 0 1 1 "maps/level.tweny2map"` adds a map at the scene origin. Keep the scene, maps, and their tilesets in the same relative locations when moving the project.

Scenes with animated sprites use `TWENY2_SCENE 3`. An `animated_sprite` record uses the sprite fields, including the first frame's region, followed by a frame count and seconds per frame. For example, `animated_sprite -1 "Runner" 160 120 0 1 1 "runner.png" 16 24 0 0 32 48 4 0.125` plays four adjacent 32 by 48 pixel frames. Each scene instance starts at the first frame and advances as the game updates the scene.

Scenes with links use `TWENY2_SCENE 4`. A `scene_instance` record adds a quoted source scene path after the common transform and visibility fields. `scene_instance -1 "Lamppost" 160 120 0 1 1 "props/lamppost.tweny2scene"` places a linked scene at (160, 120). A source scene can link to other scenes, with a combined hierarchy limit of 256 levels and an expansion limit of one million linked nodes. Tweny2 rejects circular references.

Open the scene in the desktop preview. Pan with the arrow keys, press **Home** to reset the view, and press **R** to reload after editing the file. **Escape** closes the preview.

```sh
./build/Tweny2ScenePreview player.tweny2scene
```

In your game's scene setup, load an asset into `Scene2DAsset` and instantiate it with the game's asset manager and renderer. Each call creates an independent tree. Use `findChild()` to look up a named direct child. Keep the texture cache and renderer alive while the scene is in use.

```cpp
#include "assets/Scene2DAsset.h"

Tweny2::Scene2DAsset asset;
std::string error;
if (!asset.load(scenePath, error)) {
    std::cerr << error << '\n';
    return false;
}
auto scene = asset.instantiate(m_assets, m_renderer.get(), error, scenePath);
if (!scene) {
    std::cerr << error << '\n';
    return false;
}
if (auto* player = scene->root().findChild("Player")) {
    player->localTransform().position = {224.0f, 160.0f};
}
setScene(std::move(scene));
```

Use `Scene2DAsset::save()` to write edited asset data from C++. It stores texture and tilemap paths relative to the destination file when possible. A scene's tilemap node is a `Tilemap2D` (include `graphics/Tilemap2D.h`). Call its `markerPosition()` for a marker in world pixels, or use `tilemap().collides()` with a rectangle in map-local pixels. The linked map supplies its layers, solid tile settings, and markers.

A linked scene node is a `SceneInstance2D` (include `core/SceneInstance2D.h`). Use `content()->findChild()` to look up a named child from the source scene. Each link has its own runtime nodes and animation state. Relative links are stored from the host file, and the source scene resolves its own assets from its directory.

## Edit a tilemap

Build the Tweny2 checkout and launch `./build/Tweny2Editor`. Choose **New** or **Open** and enter the map path. For a new map or an existing CSV, supply the tileset image path and square tile size in pixels. You can type or paste paths, or drop files into the focused path field. **New** also takes the map width and height in tiles. **Save As** writes a copy. The editor asks before switching away from unsaved edits or replacing an existing file.

Save as `.tweny2map` to keep the grid, tileset path, tile size, atlas columns, and solid tile IDs together. When opening a `.tweny2map`, enter only the map path. You can use **Save As** to convert an existing CSV map. Keep the saved map and its tileset in the same relative locations when moving the project.

You can also pass paths and settings at launch. Use `--new` with the map width and height in tiles to start with an empty map. Saving a new file requires a destination filesystem with hard-link support.

```sh
./build/Tweny2Editor level.tweny2map assets/tileset.png 32 --new 40 24
./build/Tweny2Editor level.tweny2map
./build/Tweny2Editor map.csv assets/tileset.png 32 --new 40 24
./build/Tweny2Editor map.csv assets/tileset.png 32
```

Use `./build/Tweny2Editor.exe` on Windows. Select a tile in the palette, then use **left drag** to paint and **right drag** to erase. **Middle drag** or **Space+left drag** pans. The **mouse wheel** zooms over the map and scrolls over the palette. Use **Ctrl+N** for New, **Ctrl+O** for Open, **Ctrl+S** to save, and **Ctrl+Shift+S** for Save As. **Ctrl+Z** undoes a stroke and **Ctrl+Y** redoes it. **F** fits the map to the canvas and **G** toggles the grid.

Map files use the same CSV format as `Tilemap::load()`. Pass the same tile size and tileset column count when loading the map in your game. By default, the editor uses every full tile column in the image. Use `--tileset-columns COUNT` to use a narrower atlas layout. Tile ID 0 is empty and other IDs run left to right across the atlas, starting at 1.

Use **Play** or **F5** to test the current map, including unsaved edits. Move with **WASD** or the arrow keys. Press **Escape** or **F5** to return to editing. Move the pointer over a walkable tile before pressing **F5** to start there.

Select a tile in the palette and use **Solid** to toggle whether it blocks movement. New maps and CSV previews start with tile ID 2 marked solid. `.tweny2map` files save these settings for the editor and engine. CSV files store tile IDs, so games using CSV can configure their own collision IDs with `Tilemap::setSolidTiles()`.

In **Layers**, use **+** to add an overlay, then select its row before painting. Scroll over the panel to reach more layers. The top layer draws last. Use **Up**, **Down**, and **-** to reorder or remove overlays. Layer changes and brush strokes support undo and redo. **Base** always uses the Solid tiles for collision. Turn on **Collide** for an overlay to include its Solid tiles in Play mode and in your game.

Save layered maps as `.tweny2map` to keep the layer order and collision settings. **Save As** to CSV exports the topmost non-empty tile in each cell and keeps the layered map open for editing.

## Place named markers

Choose **Mark** or press **M** to switch to marker editing. Click a map tile to place a marker or select one already there. **+** places a new marker on the next tile you click. Select a marker and use **Move**, **Rename**, or **-** to edit it. These changes support undo and redo. In **Mark** mode, Play starts at the selected marker if its tile is walkable.

Save markers in `.tweny2map` files. After calling `Tilemap::loadAsset()` in your game, use `map.markerPosition("Player spawn")` to look up that marker by its exact name. The result is an `std::optional<SDL_FPoint>` containing the tile center in world pixels when the marker exists. Use markers for positions such as spawn points, exits, and pickups. CSV export writes the tile grid.

In a game, load a native map through `Tilemap::loadAsset()`. Pass the map path, an `AssetManager`, and the SDL renderer. The map uses the cached tileset and the saved solid tile IDs. Keep the asset manager and its texture cache alive while the map is in use.

```cpp
Tweny2::Tilemap map;
std::string error;
if (!map.loadAsset(mapPath, assets, renderer.get(), error)) {
    std::cerr << error << '\n';
}
```

## Build the engine and run the sample

```sh
cmake -S . -B build
cmake --build build
./build/Tweny2
(cd build && ctest --output-on-failure)
```

Use `./build/Tweny2.exe` on Windows. In the sample, use **WASD** to move, walk through the east doorway to see the camera scroll, and press **Escape** to exit. CTest checks map loading, collision, scene trees, sprite rendering, and engine startup. The headless startup check skips when SDL cannot create an accelerated offscreen renderer.

Existing CMake projects can add Tweny2 with `add_subdirectory()` and link `Tweny2::App` for game executables or `Tweny2::Engine` for libraries. To build the engine on its own, configure the Tweny2 checkout with `-DTWENY2_BUILD_DEMO=OFF -DTWENY2_BUILD_EDITOR=OFF -DBUILD_TESTING=OFF`.
