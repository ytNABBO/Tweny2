#pragma once

#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace Tweny2 {
    enum class AssetSaveMode { Replace, CreateNew };

    // Write to a temporary file beside the destination before publishing it.
    bool writeAssetFile(const std::filesystem::path& path, std::string& error, AssetSaveMode mode,
                        std::string_view kind, const std::function<bool(std::FILE*)>& write);
    bool writeAssetText(std::FILE* file, std::string_view text);
}
