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

    inline constexpr int MAX_SCENE_DEPTH = 256;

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
        // A node can hold only one asset.
        std::optional<std::filesystem::path> tilemapPath = std::nullopt;
        std::optional<std::filesystem::path> scenePath = std::nullopt;
    };

    struct Scene2DAsset {
        std::vector<Scene2DNodeData> nodes;

        // Relative assets are resolved from the scene's directory. A failed load preserves this asset.
        bool load(const std::filesystem::path& path, std::string& error);

        // Relative asset paths supplied by the caller are relative to the working directory.
        bool save(const std::filesystem::path& path, std::string& error,
                  AssetSaveMode mode = AssetSaveMode::Replace) const;

        bool validate(std::string& error) const;

        // Check linked scene files without loading textures. Pass the file that owns these records, if known.
        bool validateSceneLinks(const std::filesystem::path& owner, std::string& error) const;

        // Keep the asset manager and its texture cache alive while using the scene. The optional owner identifies
        // this scene when checking links back to it, including when its current contents are in memory.
        std::unique_ptr<Scene2D> instantiate(AssetManager& assets, SDL_Renderer* renderer, std::string& error,
                                             const std::filesystem::path& owner = {}) const;
    };
}
