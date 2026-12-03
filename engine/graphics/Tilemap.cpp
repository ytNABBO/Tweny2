#include "Tilemap.h"
#include "TilemapAsset.h"
#include "../assets/AssetManager.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <utility>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    namespace {
        struct LoadLimits {
            int maxTileId;
            int maxDimension;
        };

        std::optional<LoadLimits> validateLoadOptions(Texture* tileset, int tileSize, int tilesetCols,
                                                      std::string& error) {
            if (tileSize <= 0 || tilesetCols <= 0) {
                error = "tile size and tileset column count must be positive";
                return std::nullopt;
            }

            int maxTileId = std::numeric_limits<int>::max();
            if (tileset) {
                if (!tileset->isValid()) {
                    error = "the supplied tileset texture has not been loaded";
                    return std::nullopt;
                }
                const int tilesetRows = tileset->getHeight() / tileSize;
                if (tilesetRows == 0 || tilesetCols > tileset->getWidth() / tileSize) {
                    error = "the tile size and column count do not fit the tileset texture";
                    return std::nullopt;
                }
                if (tilesetRows <= maxTileId / tilesetCols) {
                    maxTileId = tilesetRows * tilesetCols;
                }
            }

            return LoadLimits{maxTileId, std::numeric_limits<int>::max() / tileSize};
        }

        bool validateSnapshot(const TilemapData& data, const LoadLimits& limits, std::string& error) {
            if (data.columns() == 0 || data.rows() == 0) {
                error = "the map data is empty";
                return false;
            }
            if (data.columns() > limits.maxDimension || data.rows() > limits.maxDimension) {
                error = "map dimensions are too large";
                return false;
            }
            if (limits.maxTileId == std::numeric_limits<int>::max()) {
                return true;
            }
            for (int row = 0; row < data.rows(); ++row) {
                for (int column = 0; column < data.columns(); ++column) {
                    const int tileId = data.tileAt(column, row);
                    if (tileId > limits.maxTileId) {
                        error = "tile ID " + std::to_string(tileId) + " at row " + std::to_string(row + 1) +
                                ", column " + std::to_string(column + 1) + " is outside the tileset";
                        return false;
                    }
                }
            }
            return true;
        }
    }

    bool Tilemap::load(const std::string& mapPath, Texture* tileset, int tileSize, int tilesetCols) {
        if (mapPath.empty() || mapPath.find('\0') != std::string::npos) {
            std::cerr << "Tilemap::load error: expected a non-empty map path without null bytes\n";
            return false;
        }
        std::string error;
        const auto limits = validateLoadOptions(tileset, tileSize, tilesetCols, error);
        if (!limits) {
            std::cerr << "Tilemap::load error: " << error << '\n';
            return false;
        }

        TilemapData map;
        try {
            if (!map.load(std::filesystem::u8path(mapPath), limits->maxTileId, limits->maxDimension, error)) {
                std::cerr << "Tilemap::load error: " << error << '\n';
                return false;
            }
        } catch (const std::filesystem::filesystem_error& pathError) {
            std::cerr << "Tilemap::load error: invalid map path '" << mapPath << "': " << pathError.what() << '\n';
            return false;
        }

        applyLoadedMap(std::move(map), tileset, tileSize, tilesetCols);
        return true;
    }

    bool Tilemap::load(const TilemapData& data, Texture* tileset, int tileSize, int tilesetCols) {
        std::string error;
        const auto limits = validateLoadOptions(tileset, tileSize, tilesetCols, error);
        if (!limits || !validateSnapshot(data, *limits, error)) {
            std::cerr << "Tilemap::load error: " << error << '\n';
            return false;
        }

        applyLoadedMap(data, tileset, tileSize, tilesetCols);
        return true;
    }

    bool Tilemap::loadAsset(const std::filesystem::path& path, AssetManager& assets, SDL_Renderer* renderer,
                            std::string& error) {
        if (!renderer) {
            error = "an SDL renderer is required to load a native tilemap";
            return false;
        }

        TilemapAsset asset;
        if (!asset.load(path, error)) {
            return false;
        }

        const auto& settings = asset.settings;
        const auto texturePath = settings.tilesetPath.u8string();
        Texture* tileset = assets.loadTexture(renderer, settings.tilesetPath.generic_u8string(), texturePath);
        if (!tileset) {
            error = "could not load tileset '" + texturePath + "': " + SDL_GetError();
            return false;
        }

        const auto limits = validateLoadOptions(tileset, settings.tileSize, settings.tilesetColumns, error);
        if (!limits || !validateSnapshot(asset.data, *limits, error)) {
            return false;
        }

        applyLoadedMap(std::move(asset.data), tileset, settings.tileSize, settings.tilesetColumns);
        setSolidTiles(std::move(asset.settings.solidTiles));
        error.clear();
        return true;
    }

    void Tilemap::applyLoadedMap(TilemapData data, Texture* tileset, int tileSize, int tilesetCols) {
        m_map = std::move(data);
        m_tileset = tileset;
        m_tileSize = tileSize;
        m_tilesetCols = tilesetCols;
        std::cout << "Tilemap loaded: " << m_map.columns() << "x" << m_map.rows() << " tiles\n";
    }

    void Tilemap::draw(SDL_Renderer* renderer, float offsetX, float offsetY) {
        SDL_Texture* texture = m_tileset ? m_tileset->getSDLTexture() : nullptr;
        if (!renderer || !texture) {
            return;
        }

        for (int row = 0; row < m_map.rows(); row++) {
            for (int col = 0; col < m_map.columns(); col++) {
                int tileID = m_map.tileAt(col, row);
                
                // Skip empty tiles
                if (tileID == 0) {
                    continue;
                }

                // Calculate the tile's position in the tileset
                int tilesetRow = (tileID - 1) / m_tilesetCols; // Subtract 1 because tile IDs start at 1
                int tilesetCol = (tileID - 1) % m_tilesetCols;

                // srcRect — region of the tileset for this tile ID
                SDL_Rect srcRect = {
                    tilesetCol * m_tileSize,
                    tilesetRow * m_tileSize,
                    m_tileSize,
                    m_tileSize
                };

                // dstRect — screen position with the camera offset applied
                SDL_FRect dstRect = {
                    (float)(col * m_tileSize) - offsetX,
                    (float)(row * m_tileSize) - offsetY,
                    (float)m_tileSize,
                    (float)m_tileSize
                };

                SDL_RenderCopyF(renderer, texture, &srcRect, &dstRect);
            }
        }
    }

    void Tilemap::setSolidTiles(std::vector<int> tileIDs) {
        m_solidTiles = std::move(tileIDs);
    }

    bool Tilemap::isSolid(int tileID) const {
        return tileID > 0 && std::find(m_solidTiles.begin(), m_solidTiles.end(), tileID) != m_solidTiles.end();
    }

    bool Tilemap::collides(float x, float y, float w, float h) const {
        if (m_map.rows() == 0 || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h)) {
            return false;
        }

        const double left = std::max(0.0, static_cast<double>(x));
        const double top = std::max(0.0, static_cast<double>(y));
        const double right = std::min<double>(getWidthPixels(), static_cast<double>(x) + w);
        const double bottom = std::min<double>(getHeightPixels(), static_cast<double>(y) + h);
        if (left >= right || top >= bottom) {
            return false;
        }

        // The right and bottom edges are exclusive, so touching a tile does not count as overlap.
        const int firstCol = static_cast<int>(left / m_tileSize);
        const int firstRow = static_cast<int>(top / m_tileSize);
        const int endCol = static_cast<int>(std::ceil(right / m_tileSize));
        const int endRow = static_cast<int>(std::ceil(bottom / m_tileSize));

        for (int row = firstRow; row < endRow; row++) {
            for (int col = firstCol; col < endCol; col++) {
                if (isSolid(m_map.tileAt(col, row))) {
                    return true; // Found a solid tile
                }
            }
        }

        return false;
    }
}
