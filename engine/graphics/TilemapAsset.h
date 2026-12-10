#pragma once

#include "TilemapData.h"

#include <filesystem>
#include <string>
#include <vector>

namespace Tweny2 {
    struct TilemapSettings {
        std::filesystem::path tilesetPath;
        int tileSize = 32;
        int tilesetColumns = 1;
        std::vector<int> solidTiles{2};
    };

    struct TilemapAsset {
        TilemapData data;
        TilemapSettings settings;
        std::vector<TilemapLayer> layers;
        std::vector<TilemapMarker> markers;

        // Resolve the tileset from the map's directory. A failed load preserves this asset.
        bool load(const std::filesystem::path& path, std::string& error);

        // Relative tileset paths supplied by the caller are relative to the working directory.
        static bool save(const std::filesystem::path& path, const TilemapData& data,
                         const TilemapSettings& settings, std::string& error,
                         TilemapSaveMode mode = TilemapSaveMode::Replace);
        static bool save(const std::filesystem::path& path, const TilemapData& data,
                         const TilemapSettings& settings, const std::vector<TilemapLayer>& layers,
                         std::string& error, TilemapSaveMode mode = TilemapSaveMode::Replace);
        static bool save(const std::filesystem::path& path, const TilemapData& data,
                         const TilemapSettings& settings, const std::vector<TilemapLayer>& layers,
                         const std::vector<TilemapMarker>& markers,
                         std::string& error, TilemapSaveMode mode = TilemapSaveMode::Replace);
    };

    bool isTilemapAssetPath(const std::filesystem::path& path);
}
