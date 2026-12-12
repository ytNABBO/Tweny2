#pragma once

#include "AssetFile.h"
#include "core/Scene2D.h"
#include "graphics/Sprite2D.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Tweny2 {
    class AssetManager;

    struct Scene2DSpriteData {
        std::filesystem::path texturePath;
        SDL_FPoint origin{};
        std::optional<SDL_Rect> region;
        // Animated sprites use the region as the first frame of a horizontal strip.
        std::optional<SpriteAnimationData> animation = std::nullopt;
    };

    struct Scene2DNodeData {
        // Use -1 for the scene root, or the index of an earlier node.
        int parent = -1;
        std::string name;
        Transform2D transform;
        bool visible = true;
        std::optional<Scene2DSpriteData> sprite;
        // A native tilemap reference. A node can have either a sprite or a tilemap.
        std::optional<std::filesystem::path> tilemapPath = std::nullopt;
    };

    struct Scene2DAsset {
        std::vector<Scene2DNodeData> nodes;

        // Relative textures and tilemaps are resolved from the scene's directory. A failed load preserves this asset.
        bool load(const std::filesystem::path& path, std::string& error);

        // Relative asset paths supplied by the caller are relative to the working directory.
        bool save(const std::filesystem::path& path, std::string& error,
                  AssetSaveMode mode = AssetSaveMode::Replace) const;

        bool validate(std::string& error) const;

        // Keep the asset manager and its texture cache alive while using the scene.
        std::unique_ptr<Scene2D> instantiate(AssetManager& assets, SDL_Renderer* renderer, std::string& error) const;
    };
}
