#include "Tilemap.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string_view>
#include <utility>

namespace {
    std::string_view trim(std::string_view text) {
        constexpr std::string_view whitespace = " \t\r\n\f\v";
        const auto first = text.find_first_not_of(whitespace);
        if (first == std::string_view::npos) {
            return {};
        }

        const auto last = text.find_last_not_of(whitespace);
        return text.substr(first, last - first + 1);
    }

    bool parseTileID(std::string_view token, int& tileID) {
        token = trim(token);
        if (token.empty()) {
            return false;
        }
        if (token.size() > 1 && token.front() == '+' && token[1] != '-') {
            token.remove_prefix(1);
        }

        const char* end = token.data() + token.size();
        const auto parsed = std::from_chars(token.data(), end, tileID);
        return parsed.ec == std::errc{} && parsed.ptr == end && tileID >= 0;
    }
}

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

        int tilesetRows = 0;
        if (tileset) {
            if (!tileset->isValid()) {
                std::cerr << "Tilemap::load error: the supplied tileset texture has not been loaded\n";
                return false;
            }
            tilesetRows = tileset->getHeight() / tileSize;
            if (tilesetRows == 0 || tilesetCols > tileset->getWidth() / tileSize) {
                std::cerr << "Tilemap::load error: the tile size and column count do not fit the tileset texture\n";
                return false;
            }
        }

        std::ifstream file;
        try {
            file.open(std::filesystem::u8path(mapPath));
        } catch (const std::filesystem::filesystem_error& error) {
            std::cerr << "Tilemap::load error: invalid map path '" << mapPath << "': " << error.what() << '\n';
            return false;
        }
        if (!file.is_open()) {
            std::cerr << "Tilemap::load error: cannot open '" << mapPath << "'\n";
            return false;
        }

        const auto maxTilesPerAxis = static_cast<std::size_t>(std::numeric_limits<int>::max() / tileSize);
        std::vector<std::vector<int>> map;
        std::size_t lineNumber = 0;
        std::string line;
        while (std::getline(file, line)) {
            ++lineNumber;
            std::string_view cells = trim(line);
            if (cells.empty()) {
                continue;
            }

            std::vector<int> row;
            for (;;) {
                const auto comma = cells.find(',');
                int tileID = 0;
                if (!parseTileID(cells.substr(0, comma), tileID)) {
                    std::cerr << "Tilemap::load error in '" << mapPath << "', line " << lineNumber
                              << ", column " << row.size() + 1 << ": expected a non-negative integer tile ID in range\n";
                    return false;
                }
                if (tileset && tileID > 0 && (tileID - 1) / tilesetCols >= tilesetRows) {
                    std::cerr << "Tilemap::load error in '" << mapPath << "', line " << lineNumber
                              << ", column " << row.size() + 1 << ": tile ID " << tileID
                              << " is outside the tileset\n";
                    return false;
                }
                row.push_back(tileID);
                if (comma == std::string_view::npos) {
                    break;
                }
                cells.remove_prefix(comma + 1);
            }

            if (!map.empty() && row.size() != map.front().size()) {
                std::cerr << "Tilemap::load error in '" << mapPath << "', line " << lineNumber
                          << ": expected " << map.front().size() << " columns, got " << row.size() << '\n';
                return false;
            }
            if (row.size() > maxTilesPerAxis || map.size() >= maxTilesPerAxis) {
                std::cerr << "Tilemap::load error: map dimensions are too large in '" << mapPath << "'\n";
                return false;
            }
            map.push_back(std::move(row));
        }

        if (file.bad() || !file.eof()) {
            std::cerr << "Tilemap::load error: could not read '" << mapPath << "'\n";
            return false;
        }
        if (map.empty()) {
            std::cerr << "Tilemap::load error: no tile rows found in '" << mapPath << "'\n";
            return false;
        }

        m_rows = static_cast<int>(map.size());
        m_cols = static_cast<int>(map.front().size());
        m_map = std::move(map);
        m_tileset = tileset;
        m_tileSize = tileSize;
        m_tilesetCols = tilesetCols;
        std::cout << "Tilemap loaded: " << m_cols << "x" << m_rows << " tiles\n";

        return true;
    }

    void Tilemap::draw(SDL_Renderer* renderer, float offsetX, float offsetY) {
        SDL_Texture* texture = m_tileset ? m_tileset->getSDLTexture() : nullptr;
        if (!renderer || !texture || m_map.empty()) {
            return;
        }

        for (int row = 0; row < m_rows; row++) {
            for (int col = 0; col < m_cols; col++) {
                int tileID = m_map[row][col];
                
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
        if (m_map.empty() || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h)) {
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
                if (isSolid(m_map[row][col])) {
                    return true; // Found a solid tile
                }
            }
        }

        return false;
    }
}
