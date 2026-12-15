#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <filesystem>
#include <optional>
#include <vector>
#include <string>
#include <string_view>
#include "Texture.h"
#include "TilemapData.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    class AssetManager;
    struct Transform2D;

    // Handles a tile map — loading, drawing, and collisions
    class Tilemap {
        public:
            // Load a CSV map using an existing tileset texture, or pass nullptr for a collision-only map.
            // The texture must outlive the map. A failed load preserves the current map.
            // tileSize — width and height of a tile in pixels
            // tilesetCols — number of columns in the tileset
            bool load(const std::string& mapPath, Texture* tileset, int tileSize, int tilesetCols);

            // Load a snapshot of an in-memory map and any overlays, in bottom-to-top order.
            bool load(const TilemapData& data, Texture* tileset, int tileSize, int tilesetCols,
                      const std::vector<TilemapLayer>& layers = {});

            // Load a native map and its tileset from the asset cache. A failed load preserves this map.
            bool loadAsset(const std::filesystem::path& path, AssetManager& assets, SDL_Renderer* renderer,
                           std::string& error);

            const std::vector<TilemapMarker>& markers() const { return m_markers; }
            // Return the center of the named marker's tile in world pixels.
            std::optional<SDL_FPoint> markerPosition(std::string_view name) const;
            
            void draw(SDL_Renderer* renderer, float offsetX = 0.0f, float offsetY = 0.0f); // Draws the entire map to screen

            // Draw the map with its top-left corner at the transform's position.
            void drawTransformed(SDL_Renderer* renderer, const Transform2D& transform) const;

            // Whether a local point is over a nonempty tile in any drawn layer.
            bool hasDrawableTileAt(SDL_FPoint point) const;

            // Set the positive tile IDs that block movement. The default is ID 2.
            // CSV and snapshot loads keep this selection. Native maps supply their own solid IDs.
            // An empty list disables tile collisions.
            void setSolidTiles(std::vector<int> tileIDs);

            bool isSolid(int tileID) const; // Returns true if the tile ID is solid
            
            bool collides(float x, float y, float w, float h) const; // Returns true if the rectangle overlaps a solid tile
            
            int getWidthPixels()  const { return m_map.columns() * m_tileSize; } // Returns map width in px
            
            int getHeightPixels() const { return m_map.rows() * m_tileSize; } // Returns map height in px

            int getTileSize() const { return m_tileSize; }

        private:
            void applyLoadedMap(TilemapData data, Texture* tileset, int tileSize, int tilesetCols,
                                std::vector<TilemapLayer> layers = {}, std::vector<TilemapMarker> markers = {});
            void drawLayer(const TilemapData& data, SDL_Renderer* renderer, SDL_Texture* texture,
                           const Transform2D& transform) const;

            TilemapData m_map;
            std::vector<TilemapLayer> m_layers;
            std::vector<TilemapMarker> m_markers;
            Texture* m_tileset = nullptr; // Tileset — texture pointer (does not own it)
            int m_tileSize = 32; // Size of each tile in pixels
            int m_tilesetCols = 1; // Number of columns in the tileset

            std::vector<int> m_solidTiles{2};
    };
}
