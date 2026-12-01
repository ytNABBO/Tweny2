#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <vector>
#include <string>
#include "Texture.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles a tile map — loading, drawing, and collisions
    class Tilemap {
        public:
            // Loads the map from a text file and the tileset from an image
            // tileSize — size of each tile in px
            // tilesetCols — number of columns in the tileset
            bool load(const std::string& mapPath, Texture* tileset, int tileSize, int tilesetCols);
            
            void draw(SDL_Renderer* renderer, float offsetX = 0.0f, float offsetY = 0.0f); // Draws the entire map to screen
            
            bool isSolid(int tileID) const; // Returns true if the tile at that position is solid (blocks movement)
            
            bool collides(float x, float y, float w, float h) const; // Returns true if the AABB rectangle collides with a solid tile
            
            int getWidthPixels()  const { return m_cols * m_tileSize; } // Returns map width in px
            
            int getHeightPixels() const { return m_rows * m_tileSize; } // Returns map height in px

        private:
            std::vector<std::vector<int>> m_map; // 2D matrix of tile IDs
            Texture* m_tileset = nullptr; // Tileset — texture pointer (does not own it)
            int m_tileSize = 32; // Size of each tile in pixels
            int m_tilesetCols = 1; // Number of columns in the tileset
            int m_rows = 0; // Number of map rows
            int m_cols = 0; // Number of map columns

            // Tile IDs considered solid — the player cannot cross them
            // 0 = empty tile (transparent), others depend on the tileset
            std::vector<int> m_solidTiles;
    };
}