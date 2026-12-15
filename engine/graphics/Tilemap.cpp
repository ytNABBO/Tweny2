#include "Tilemap.h"
#include "TilemapAsset.h"
#include "../assets/AssetManager.h"
#include "../core/Node2D.h"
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

        bool validateTiles(const TilemapData& data, int maxTileId, std::string& error) {
            if (maxTileId == std::numeric_limits<int>::max()) {
                return true;
            }
            for (int row = 0; row < data.rows(); ++row) {
                for (int column = 0; column < data.columns(); ++column) {
                    const int tileId = data.tileAt(column, row);
                    if (tileId > maxTileId) {
                        error = "tile ID " + std::to_string(tileId) + " at row " + std::to_string(row + 1) +
                                ", column " + std::to_string(column + 1) + " is outside the tileset";
                        return false;
                    }
                }
            }
            return true;
        }

        bool validateSnapshot(const TilemapData& data, const std::vector<TilemapLayer>& layers,
                              const LoadLimits& limits, std::string& error) {
            if (data.columns() == 0 || data.rows() == 0) {
                error = "the map data is empty";
                return false;
            }
            if (data.columns() > limits.maxDimension || data.rows() > limits.maxDimension) {
                error = "map dimensions are too large";
                return false;
            }
            if (!validateTiles(data, limits.maxTileId, error)) {
                return false;
            }
            for (const auto& layer : layers) {
                if (layer.data.columns() != data.columns() || layer.data.rows() != data.rows()) {
                    error = "layer '" + layer.name + "' must match the base map's dimensions";
                    return false;
                }
                if (!validateTiles(layer.data, limits.maxTileId, error)) {
                    error = "layer '" + layer.name + "': " + error;
                    return false;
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

    bool Tilemap::load(const TilemapData& data, Texture* tileset, int tileSize, int tilesetCols,
                       const std::vector<TilemapLayer>& layers) {
        std::string error;
        const auto limits = validateLoadOptions(tileset, tileSize, tilesetCols, error);
        if (!limits || !validateSnapshot(data, layers, *limits, error)) {
            std::cerr << "Tilemap::load error: " << error << '\n';
            return false;
        }

        applyLoadedMap(data, tileset, tileSize, tilesetCols, layers);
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
        if (!limits || !validateSnapshot(asset.data, asset.layers, *limits, error)) {
            return false;
        }

        applyLoadedMap(std::move(asset.data), tileset, settings.tileSize, settings.tilesetColumns,
                       std::move(asset.layers), std::move(asset.markers));
        setSolidTiles(std::move(asset.settings.solidTiles));
        error.clear();
        return true;
    }

    void Tilemap::applyLoadedMap(TilemapData data, Texture* tileset, int tileSize, int tilesetCols,
                                  std::vector<TilemapLayer> layers, std::vector<TilemapMarker> markers) {
        m_map = std::move(data);
        m_layers = std::move(layers);
        m_markers = std::move(markers);
        m_tileset = tileset;
        m_tileSize = tileSize;
        m_tilesetCols = tilesetCols;
        std::cout << "Tilemap loaded: " << m_map.columns() << "x" << m_map.rows() << " tiles\n";
    }

    std::optional<SDL_FPoint> Tilemap::markerPosition(std::string_view name) const {
        const auto marker = std::find_if(m_markers.begin(), m_markers.end(), [&](const TilemapMarker& entry) {
            return entry.name == name;
        });
        if (marker == m_markers.end()) {
            return std::nullopt;
        }

        return SDL_FPoint{static_cast<float>((marker->column + 0.5) * m_tileSize),
                          static_cast<float>((marker->row + 0.5) * m_tileSize)};
    }

    void Tilemap::draw(SDL_Renderer* renderer, float offsetX, float offsetY) {
        drawTransformed(renderer, Transform2D{{-offsetX, -offsetY}});
    }

    bool Tilemap::hasDrawableTileAt(SDL_FPoint point) const {
        const double x = point.x;
        const double y = point.y;
        if (!m_tileset || !m_tileset->isValid() ||
            !(x >= 0.0 && x < getWidthPixels() && y >= 0.0 && y < getHeightPixels())) {
            return false;
        }
        const int column = static_cast<int>(x / m_tileSize);
        const int row = static_cast<int>(y / m_tileSize);
        return m_map.tileAt(column, row) != 0 || std::any_of(m_layers.begin(), m_layers.end(),
            [&](const TilemapLayer& layer) { return layer.data.tileAt(column, row) != 0; });
    }

    void Tilemap::drawTransformed(SDL_Renderer* renderer, const Transform2D& transform) const {
        SDL_Texture* texture = m_tileset ? m_tileset->getSDLTexture() : nullptr;
        const float tileSize = m_tileSize * std::abs(transform.scale);
        if (!renderer || !texture || tileSize <= 0.0f || !std::isfinite(tileSize) ||
            !std::isfinite(transform.position.x) || !std::isfinite(transform.position.y) ||
            !std::isfinite(transform.rotation)) {
            return;
        }

        drawLayer(m_map, renderer, texture, transform);
        for (const auto& layer : m_layers) {
            drawLayer(layer.data, renderer, texture, transform);
        }
    }

    void Tilemap::drawLayer(const TilemapData& data, SDL_Renderer* renderer, SDL_Texture* texture,
                            const Transform2D& transform) const {
        const float tileSize = static_cast<float>(m_tileSize);
        const float scaledTileSize = tileSize * std::abs(transform.scale);
        const Transform2D basis{{}, transform.rotation, transform.scale};
        const SDL_FPoint across = basis.transformPoint({tileSize, 0.0f});
        const SDL_FPoint down = basis.transformPoint({0.0f, tileSize});
        const auto point = [&](int column, int row) {
            return SDL_FPoint{(transform.position.x + row * down.x) + column * across.x,
                              (transform.position.y + row * down.y) + column * across.y};
        };
        float renderScaleX = 1.0f;
        float renderScaleY = 1.0f;
        SDL_RenderGetScale(renderer, &renderScaleX, &renderScaleY);
        const auto drawablePoint = [&](SDL_FPoint position) {
            // Leave room for viewport offsets and fixed-point edge arithmetic in software SDL.
            constexpr double coordinateLimit = std::numeric_limits<int>::max() / 8.0;
            return std::abs(static_cast<double>(position.x) * renderScaleX) < coordinateLimit &&
                   std::abs(static_cast<double>(position.y) * renderScaleY) < coordinateLimit;
        };
        const SDL_FPoint tileOrigin{};
        const double rotation = std::fmod(static_cast<double>(transform.rotation), 360.0);
        const double drawRotation = rotation + (transform.scale < 0.0f ? 180.0 : 0.0);
        const bool transformed = rotation != 0.0 || transform.scale != 1.0f;
#if SDL_VERSION_ATLEAST(2, 0, 18)
        SDL_Color color{255, 255, 255, 255};
        if (transformed) {
            SDL_GetTextureColorMod(texture, &color.r, &color.g, &color.b);
            SDL_GetTextureAlphaMod(texture, &color.a);
        }
        const float textureWidth = static_cast<float>(m_tileset->getWidth());
        const float textureHeight = static_cast<float>(m_tileset->getHeight());
        const auto textureCoordinate = [](int pixel, float extent) {
            // SDL's software renderer truncates UVs when converting back to atlas pixels.
            return std::nextafter(pixel / extent, 1.0f);
        };
#endif

        for (int row = 0; row < data.rows(); row++) {
            for (int col = 0; col < data.columns(); col++) {
                const int tileID = data.tileAt(col, row);
                if (tileID == 0) {
                    continue;
                }

                const int tilesetRow = (tileID - 1) / m_tilesetCols;
                const int tilesetCol = (tileID - 1) % m_tilesetCols;
                const SDL_Rect source{tilesetCol * m_tileSize, tilesetRow * m_tileSize, m_tileSize, m_tileSize};
                const SDL_FPoint topLeft = point(col, row);
                const SDL_FPoint bottomRight = point(col + 1, row + 1);
                if (!drawablePoint(topLeft) || !drawablePoint(bottomRight)) {
                    continue;
                }
                if (transformed) {
                    const SDL_FPoint topRight = point(col + 1, row);
                    const SDL_FPoint bottomLeft = point(col, row + 1);
                    if (!drawablePoint(topRight) || !drawablePoint(bottomLeft)) {
                        continue;
                    }
#if SDL_VERSION_ATLEAST(2, 0, 18)
                    const float u0 = textureCoordinate(source.x, textureWidth);
                    const float v0 = textureCoordinate(source.y, textureHeight);
                    const float u1 = textureCoordinate(source.x + source.w, textureWidth);
                    const float v1 = textureCoordinate(source.y + source.h, textureHeight);
                    const SDL_Vertex vertices[]{
                        {topLeft, color, {u0, v0}},
                        {topRight, color, {u1, v0}},
                        {bottomRight, color, {u1, v1}},
                        {bottomLeft, color, {u0, v1}},
                    };
                    constexpr int triangles[]{0, 1, 2, 0, 2, 3};
                    // Submit separately so SDL's software renderer keeps shared tile edges
                    // instead of rounding each axis-aligned quad's destination independently.
                    if (SDL_RenderGeometry(renderer, texture, vertices, 4, triangles, 3) == 0) {
                        SDL_RenderGeometry(renderer, texture, vertices, 4, triangles + 3, 3);
                        continue;
                    }
#endif
                }
                const SDL_FRect destination{topLeft.x, topLeft.y, scaledTileSize, scaledTileSize};
                if (drawRotation == 0.0) {
                    SDL_RenderCopyF(renderer, texture, &source, &destination);
                } else {
                    SDL_RenderCopyExF(renderer, texture, &source, &destination, drawRotation, &tileOrigin, SDL_FLIP_NONE);
                }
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
        if (m_map.rows() == 0 || m_solidTiles.empty() ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h)) {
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

        const auto collidesLayer = [&](const TilemapData& data) {
            for (int row = firstRow; row < endRow; ++row) {
                for (int col = firstCol; col < endCol; ++col) {
                    if (isSolid(data.tileAt(col, row))) {
                        return true;
                    }
                }
            }
            return false;
        };

        return collidesLayer(m_map) || std::any_of(m_layers.begin(), m_layers.end(), [&](const TilemapLayer& layer) {
            return layer.collidable && collidesLayer(layer.data);
        });
    }
}
