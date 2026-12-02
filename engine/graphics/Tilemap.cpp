#include "Tilemap.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <utility>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool Tilemap::load(const std::string& mapPath, Texture* tileset, int tileSize, int tilesetCols) {
        if (mapPath.empty() || mapPath.find('\0') != std::string::npos) {
            std::cerr << "Tilemap::load error: expected a non-empty map path without null bytes\n";
            return false;
        }
        if (tileSize <= 0 || tilesetCols <= 0) {
            std::cerr << "Tilemap::load error: tile size and tileset column count must be positive\n";
            return false;
        }

        int maxTileId = std::numeric_limits<int>::max();
        if (tileset) {
            if (!tileset->isValid()) {
                std::cerr << "Tilemap::load error: the supplied tileset texture has not been loaded\n";
                return false;
            }
            const int tilesetRows = tileset->getHeight() / tileSize;
            if (tilesetRows == 0 || tilesetCols > tileset->getWidth() / tileSize) {
                std::cerr << "Tilemap::load error: the tile size and column count do not fit the tileset texture\n";
                return false;
            }
            if (tilesetRows <= maxTileId / tilesetCols) {
                maxTileId = tilesetRows * tilesetCols;
            }
        }

        try {
            std::string error;
            const int maxDimension = std::numeric_limits<int>::max() / tileSize;
            if (!m_map.load(std::filesystem::u8path(mapPath), maxTileId, maxDimension, error)) {
                std::cerr << "Tilemap::load error: " << error << '\n';
                return false;
            }
        } catch (const std::filesystem::filesystem_error& error) {
            std::cerr << "Tilemap::load error: invalid map path '" << mapPath << "': " << error.what() << '\n';
            return false;
        }

        m_tileset = tileset;
        m_tileSize = tileSize;
        m_tilesetCols = tilesetCols;
        std::cout << "Tilemap loaded: " << m_map.columns() << "x" << m_map.rows() << " tiles\n";

        return true;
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
