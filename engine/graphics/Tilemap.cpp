#include "Tilemap.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool Tilemap::load(const std::string& mapPath, Texture* tileset, int tileSize, int tilesetCols) {
        m_tileset = tileset;
        m_tileSize = tileSize;
        m_tilesetCols = tilesetCols;
        m_map.clear();

        // Open the map's text file
        std::ifstream file(std::filesystem::u8path(mapPath));
        if (!file.is_open()) {
            std::cerr << "Tilemap::load error: cannot open '" << mapPath << "'\n";
            return false;
        }
        
        // Read the map line by line
        std::string line;
        while (std::getline(file, line)) {
            // Skip empty lines
            if (line.empty()) {
                continue;
            }

            std::vector<int> row;
            std::stringstream ss(line);
            std::string token;

            // Each row contains comma-separated numbers
            while (std::getline(ss, token, ',')) {
                row.push_back(std::stoi(token));
            }

            m_map.push_back(row);
        }

        m_rows = (int)m_map.size();
        m_cols = m_rows > 0 ? (int)m_map[0].size() : 0;

        // ID 0 represents an empty tile with no graphics or collision
        m_solidTiles = { 2 }; // ID 2 is a solid wall tile by default
        std::cout << "Tilemap loaded: " << m_cols << "x" << m_rows << " tiles\n";

        return true;
    }

    void Tilemap::draw(SDL_Renderer* renderer, float offsetX, float offsetY) {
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

                SDL_RenderCopyF(renderer, m_tileset->getSDLTexture(), &srcRect, &dstRect);
            }
        }
    }

    bool Tilemap::isSolid(int tileID) const {
        for (int id : m_solidTiles) {
            if (id == tileID) { return true; }
        }

        return false;
    }

    bool Tilemap::collides(float x, float y, float w, float h) const {
        // Check every tile the rectangle touches
        int left = (int)(x / m_tileSize);
        int right = (int)((x + w - 1) / m_tileSize);
        int top = (int)(y / m_tileSize);
        int bottom = (int)((y + h - 1) / m_tileSize);

        // Clamp the tile indices to the map bounds
        left = SDL_max(0, left);
        right = SDL_min(m_cols - 1, right);
        top = SDL_max(0, top);
        bottom = SDL_min(m_rows - 1, bottom);

        // Check whether any of the touched tiles are solid
        for (int row = top; row <= bottom; row++) {
            for (int col = left; col <= right; col++) {
                if (isSolid(m_map[row][col])) {
                    return true; // Found a solid tile
                }
            }
        }

        return false;
    }
}