#define SDL_MAIN_HANDLED
#include "graphics/Tilemap.h"
#include "graphics/TilemapAsset.h"
#include "graphics/TilemapData.h"
#include "physics/Collision.h"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
    void require(bool condition, const std::string& message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    void testOverlap(const Tweny2::Tilemap& map) {
        require(!map.collides(31.5f, 4.0f, 0.5f, 1.0f), "Horizontal edge contact must stay clear");
        require(map.collides(31.5f, 4.0f, 0.75f, 1.0f), "Horizontal quarter-pixel overlap must collide");
        require(!map.collides(4.0f, 63.5f, 1.0f, 0.5f), "Vertical edge contact must stay clear");
        require(map.collides(4.0f, 63.5f, 1.0f, 0.75f), "Vertical quarter-pixel overlap must collide");
        require(!map.collides(-0.5f, 64.0f, 0.5f, 1.0f), "Contact from outside the map must stay clear");
        require(map.collides(-0.5f, 64.0f, 0.75f, 1.0f), "Overlap from outside the map must collide");
        require(!map.collides(96.0f, 0.0f, 1.0f, 1.0f), "A rectangle beyond the map must stay clear");
        require(!map.collides(33.0f, 4.0f, 0.0f, 1.0f), "A zero-width rectangle must stay clear");
    }

    void testWallSliding(const Tweny2::Tilemap& map) {
        Tweny2::AABB body{16.0f, 8.0f, 16.0f, 16.0f};
        Tweny2::moveWithTilemap(body, 8.0f, 10.0f, map);
        require(body.x == 16.0f && body.y == 18.0f, "Movement must slide along the wall when X is blocked");

        body = {56.0f, 64.0f, 16.0f, 16.0f};
        Tweny2::moveWithTilemap(body, 4.0f, -8.0f, map);
        require(body.x == 60.0f && body.y == 64.0f, "Movement must slide along the wall when Y is blocked");
    }

    void testInvalidReloads(Tweny2::Tilemap& map) {
        const char* invalidFiles[] = {
            "empty.csv", "ragged.csv", "empty-cell.csv", "trailing-comma.csv",
            "invalid-token.csv", "negative-id.csv", "overflow.csv", "missing.csv"
        };
        for (const char* path : invalidFiles) {
            require(!map.load(path, nullptr, 64, 2), std::string("Expected load to fail for ") + path);
            require(map.getWidthPixels() == 96 && map.getHeightPixels() == 96,
                    std::string("Expected the existing dimensions after a failed load of ") + path);
            require(map.collides(32.0f, 0.0f, 1.0f, 1.0f) && !map.collides(0.0f, 0.0f, 1.0f, 1.0f),
                    std::string("Expected the existing tiles after a failed load of ") + path);
        }

        Tweny2::Texture unloadedTexture;
        require(!map.load("valid.csv", &unloadedTexture, 32, 3), "Expected an unloaded texture to be rejected");
        require(!map.load("valid.csv", nullptr, 0, 3), "Expected zero tile size to be rejected");
        require(!map.load("valid.csv", nullptr, 32, 0), "Expected zero tileset columns to be rejected");
        require(map.collides(32.0f, 0.0f, 1.0f, 1.0f), "Expected the map to survive invalid load arguments");
    }

    void testSolidTileIDs(Tweny2::Tilemap& map) {
        require(map.isSolid(2) && !map.isSolid(3), "Expected ID 2 to be solid by default");

        map.setSolidTiles({3, 0, -1});
        require(map.isSolid(3) && !map.isSolid(2) && !map.isSolid(0) && !map.isSolid(-1),
                "Only configured positive IDs may be solid");
        require(map.collides(0.0f, 32.0f, 1.0f, 1.0f) && !map.collides(32.0f, 0.0f, 1.0f, 1.0f),
                "The configured solid IDs must take effect on the active map");

        require(!map.load("ragged.csv", nullptr, 16, 2), "Expected the ragged reload to fail");
        require(map.isSolid(3) && !map.isSolid(2), "The configured solid IDs must survive a failed reload");
        require(map.load("replacement.csv", nullptr, 16, 2), "Expected the replacement map to load");
        require(map.getWidthPixels() == 32 && map.getHeightPixels() == 16, "Expected the replacement map dimensions");
        require(map.collides(0.0f, 0.0f, 1.0f, 1.0f) && !map.collides(16.0f, 0.0f, 1.0f, 1.0f),
                "The configured solid IDs must carry over to the replacement map");

        map.setSolidTiles({});
        require(!map.collides(0.0f, 0.0f, 32.0f, 16.0f), "An empty solid list must disable tile collisions");
    }

    void testEditedMapRoundTrip() {
        const char* output = "edited-roundtrip.csv";
        Tweny2::TilemapData data;
        std::string error;
        require(data.create(2, 1, error), "Expected a new tilemap grid");
        require(data.setTile(1, 0, 2), "Expected to paint a tile on the grid");
        require(data.save(output, error), "Expected a CSV export");
#ifndef _WIN32
        const auto privatePermissions = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
        std::filesystem::permissions(output, privatePermissions);
        require(data.save(output, error), "Expected to save an edited private map");
        require(std::filesystem::status(output).permissions() == privatePermissions,
                "Replacing a map must preserve its existing permissions");
#endif
        require(data.setTile(1, 0, 0), "Expected to erase the tile on the grid");
        require(!data.save(output, error, Tweny2::TilemapSaveMode::CreateNew), "Expected a new-map save to preserve the existing file");

        Tweny2::Tilemap map;
        require(map.load(output, nullptr, 32, 2), "Expected the runtime to load an editor export");
        require(map.getWidthPixels() == 64 && map.getHeightPixels() == 32, "Expected the editor dimensions in the runtime");
        require(map.collides(32.0f, 0.0f, 1.0f, 1.0f), "Expected the exported solid tile in the runtime map");
    }

    void testInMemorySnapshot() {
        std::string error;
        Tweny2::TilemapData data;
        require(data.create(2, 1, error), "Expected a new in-memory grid");
        require(data.setTile(1, 0, 7), "Expected a painted tile in the grid");

        Tweny2::Tilemap map;
        map.setSolidTiles({7});
        require(map.load(data, nullptr, 16, 1), "Expected a collision-only map from memory");
        require(data.setTile(1, 0, 0) && data.setTile(0, 0, 7), "Expected to edit the source grid");

        const Tweny2::TilemapData empty;
        Tweny2::Texture unloadedTexture;
        require(!map.load(empty, nullptr, 16, 1), "Expected empty in-memory map data to fail");
        require(!map.load(data, nullptr, std::numeric_limits<int>::max(), 1),
                "Expected pixel dimensions that overflow an int to fail");
        require(!map.load(data, nullptr, 0, 1), "Expected a zero tile size to fail");
        require(!map.load(data, nullptr, 16, 0), "Expected zero tileset columns to fail");
        require(!map.load(data, &unloadedTexture, 16, 1), "Expected an unloaded tileset to fail");
        require(map.getWidthPixels() == 32 && map.getHeightPixels() == 16,
                "Expected failed loads to preserve map dimensions");
        require(map.collides(16.0f, 0.0f, 1.0f, 1.0f) && !map.collides(0.0f, 0.0f, 1.0f, 1.0f),
                "The active snapshot must preserve the original data and custom solid tile ID");

        require(map.load(data, nullptr, 16, 1), "Expected a refreshed snapshot");
        require(map.collides(0.0f, 0.0f, 1.0f, 1.0f) && !map.collides(16.0f, 0.0f, 1.0f, 1.0f),
                "A successful reload must reflect the new data and reuse the custom solid tile ID");
    }

    void testNativeAsset() {
        namespace fs = std::filesystem;
        std::string error;
        Tweny2::TilemapData map;
        require(map.create(3, 2, error) && map.setTile(2, 1, 3), "Expected a native tile grid");

        const auto relativeTileset = fs::path("native textures") / "tile sheet.png";
        Tweny2::TilemapSettings settings;
        settings.tilesetPath = fs::current_path() / relativeTileset;
        settings.tileSize = 16;
        settings.tilesetColumns = 3;
        settings.solidTiles = {1, 3};
        const fs::path original = "authored.TWENY2MAP";
        require(Tweny2::isTilemapAssetPath(original), "Expected a case-insensitive native map suffix");
        const bool saved = Tweny2::TilemapAsset::save(original, map, settings, error);
        require(saved, "Native map save failed. " + error);

        fs::create_directories("relocated");
        const fs::path relocated = fs::path("relocated") / original;
        fs::copy_file(original, relocated, fs::copy_options::overwrite_existing);
        Tweny2::TilemapAsset asset;
        const bool loaded = asset.load(relocated, error);
        require(loaded, "Native map load failed. " + error);
        require(asset.settings.tilesetPath == fs::current_path() / "relocated" / relativeTileset,
                "A relocated map must resolve its tileset relative to the map location");
        require(asset.settings.tileSize == 16 && asset.settings.tilesetColumns == 3 &&
                asset.settings.solidTiles == settings.solidTiles, "Native map settings did not survive the round trip");
        require(asset.data.columns() == 3 && asset.data.rows() == 2 && asset.data.tileAt(2, 1) == 3,
                "Native map grid did not survive the round trip");

        std::ofstream("invalid.tweny2map") << "TWENY2_TILEMAP 99\n";
        require(!asset.load("invalid.tweny2map", error), "Expected unsupported asset version to fail");
        std::ofstream("invalid-grid.tweny2map") << "TWENY2_TILEMAP 1\n"
            "tileset \"tile sheet.png\"\ntile_size 16\ntileset_columns 3\nsolid_ids 1 3\ngrid\n0,broken\n";
        require(!asset.load("invalid-grid.tweny2map", error) && error.find("line 7") != std::string::npos,
                "Malformed native grid diagnostics must use the full file's line numbers");
        require(asset.data.tileAt(2, 1) == 3 && asset.settings.solidTiles == settings.solidTiles,
                "A failed reload must leave the previous native map intact");
    }

    void testLayeredAsset() {
        std::string error;
        Tweny2::TilemapData base;
        require(base.create(3, 2, error) && base.setTile(0, 0, 2), "Expected a base grid with a solid tile");
        Tweny2::TilemapLayer walls;
        walls.name = "Raised walls";
        walls.collidable = true;
        require(walls.data.create(3, 2, error) && walls.data.setTile(1, 0, 2), "Expected a collidable overlay");
        Tweny2::TilemapLayer decoration;
        decoration.name = "Tree tops";
        require(decoration.data.create(3, 2, error) && decoration.data.setTile(2, 0, 2), "Expected a visual overlay");

        Tweny2::TilemapSettings settings;
        settings.tilesetPath = "native textures/tile sheet.png";
        const std::filesystem::path path = "layered.tweny2map";
        const bool saved = Tweny2::TilemapAsset::save(path, base, settings, {walls, decoration}, error);
        require(saved, "Expected a layered asset save. " + error);

        Tweny2::TilemapAsset asset;
        const bool loaded = asset.load(path, error);
        require(loaded, "Expected a layered asset load. " + error);
        require(asset.layers.size() == 2 && asset.layers[0].name == walls.name && asset.layers[0].collidable &&
                asset.layers[1].name == decoration.name && !asset.layers[1].collidable,
                "Layer order, names, and collision settings must survive a native round trip");

        Tweny2::Tilemap runtime;
        require(runtime.load(asset.data, nullptr, 32, 1, asset.layers), "Expected a layered runtime snapshot");
        require(runtime.collides(0, 0, 1, 1) && runtime.collides(32, 0, 1, 1) && !runtime.collides(64, 0, 1, 1),
                "Base and collidable layer tiles should block movement while visual overlays remain walkable");
        require(runtime.load(asset.data, nullptr, 32, 1) && !runtime.collides(32, 0, 1, 1),
                "A single-layer load must clear old overlay collisions");

        require(walls.data.create(1, 1, error), "Expected a mismatched layer grid for rejection");
        require(!Tweny2::TilemapAsset::save(path, base, settings, {walls}, error),
                "Mismatched overlay dimensions must fail before replacing a native map");
        require(asset.load(path, error) && asset.layers.size() == 2, "A failed layered save must preserve the file");
        std::ofstream(path, std::ios::app) << "unexpected trailing data\n";
        require(!asset.load(path, error) && asset.layers.size() == 2, "A failed layered load must preserve the asset");
    }

    void testNamedMarkers() {
        std::string error;
        Tweny2::TilemapData grid;
        require(grid.create(4, 3, error), "Expected a grid for markers");
        Tweny2::TilemapSettings settings;
        settings.tilesetPath = "native textures/tile sheet.png";
        const std::filesystem::path path = "marked.tweny2map";
        const std::vector<Tweny2::TilemapMarker> markers{{"Player spawn", 1, 0}, {"Exit \"North\"", 3, 2}};
        const bool saved = Tweny2::TilemapAsset::save(path, grid, settings, {}, markers, error);
        require(saved, "Expected a marker-only native save. " + error);

        Tweny2::TilemapAsset asset;
        const bool loaded = asset.load(path, error);
        require(loaded, "Expected a marker-only native load. " + error);
        require(asset.layers.empty() && asset.markers.size() == 2 &&
                asset.markers[0].name == "Player spawn" && asset.markers[0].column == 1 && asset.markers[0].row == 0 &&
                asset.markers[1].name == "Exit \"North\"" && asset.markers[1].column == 3 && asset.markers[1].row == 2,
                "Marker names and tile positions must survive a native round trip");

        require(!Tweny2::TilemapAsset::save(path, grid, settings, {}, {{"Spawn", 0, 0}, {"Spawn", 1, 0}}, error),
                "Duplicate marker names must fail before replacing a native map");
        require(!Tweny2::TilemapAsset::save(path, grid, settings, {}, {{"Outside", 4, 0}}, error),
                "Markers outside the grid must fail before replacing a native map");
        require(asset.load(path, error) && asset.markers.size() == 2, "An invalid marker save must preserve the file");
        require(asset.load("authored.TWENY2MAP", error) && asset.markers.empty(), "Loading a v1 map must clear prior markers");
    }
}

int main() {
    try {
        Tweny2::Tilemap map;
        require(map.load("valid.csv", nullptr, 32, 3), "Expected a CSV with whitespace and CRLF to load");
        require(map.getWidthPixels() == 96 && map.getHeightPixels() == 96, "Expected a 3x3 map of 32-pixel tiles");
        testOverlap(map);
        testWallSliding(map);
        testInvalidReloads(map);
        testSolidTileIDs(map);
        testEditedMapRoundTrip();
        testInMemorySnapshot();
        testNativeAsset();
        testLayeredAsset();
        testNamedMarkers();
    } catch (const std::exception& error) {
        std::cerr << "Tilemap test failed. " << error.what() << '\n';
        return 1;
    }
    return 0;
}
