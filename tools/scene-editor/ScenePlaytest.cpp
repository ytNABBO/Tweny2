#include "ScenePlaytest.h"

#include "graphics/Tilemap2D.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace Tweny2SceneEditor {
    namespace {
        SDL_FPoint viewportCenter(SDL_Rect viewport) {
            return {viewport.w * 0.5f, viewport.h * 0.5f};
        }

        bool canPlayOn(const Tweny2::Tilemap& map, const Tweny2::Transform2D& transform) {
            const double tilePixels = std::abs(static_cast<double>(transform.scale)) * map.getTileSize();
            // SDL's software renderer converts screen coordinates to integers.
            constexpr double coordinateLimit = std::numeric_limits<int>::max() / 8.0;
            if (!(tilePixels > 0 && tilePixels < coordinateLimit) || !std::isfinite(transform.rotation)) {
                return false;
            }

            const float width = static_cast<float>(map.getWidthPixels());
            const float height = static_cast<float>(map.getHeightPixels());
            const SDL_FPoint corners[]{{0, 0}, {width, 0}, {width, height}, {0, height}};
            return std::all_of(std::begin(corners), std::end(corners), [&](SDL_FPoint corner) {
                const auto point = transform.transformPoint(corner);
                // Individual tiles must stay distinguishable at the scene's floating-point precision.
                const float precisionX = std::nextafter(point.x, std::numeric_limits<float>::infinity()) - point.x;
                const float precisionY = std::nextafter(point.y, std::numeric_limits<float>::infinity()) - point.y;
                return precisionX < tilePixels && precisionY < tilePixels;
            });
        }
    }

    bool ScenePlaytest::start(const Tweny2::Tilemap2D& node, std::string& error) {
        for (const Tweny2::Node2D* ancestor = &node; ancestor; ancestor = ancestor->parent()) {
            if (!ancestor->isVisible()) {
                error = "Show the tilemap and its parents before playing.";
                return false;
            }
        }

        const auto& map = node.tilemap();
        const auto transform = node.worldTransform();
        if (!canPlayOn(map, transform)) {
            error = "Change the tilemap's world transform before playing.";
            return false;
        }

        const auto& markers = map.markers();
        const auto spawn = std::find_if(markers.begin(), markers.end(), [](const auto& marker) {
            return marker.name == "Player spawn";
        });
        const SDL_Point preferred = spawn == markers.end() ? SDL_Point{-1, -1} : SDL_Point{spawn->column, spawn->row};
        Tweny2Editor::PlaytestPlayer player;
        if (!player.start(map, preferred, error)) {
            return false;
        }

        m_map = &map;
        m_transform = transform;
        m_player = player;
        return true;
    }

    void ScenePlaytest::step(float screenMoveX, float screenMoveY, float deltaTime) {
        if (!m_map) {
            return;
        }
        const Tweny2::Transform2D toMap{{}, -m_transform.rotation, std::copysign(1.0f, m_transform.scale)};
        const auto movement = toMap.transformPoint({screenMoveX, screenMoveY});
        m_player.step(*m_map, movement.x, movement.y, deltaTime);
    }

    SDL_FPoint ScenePlaytest::viewOffset(SDL_Rect viewport) const {
        const auto body = m_player.body();
        const auto center = m_transform.transformPoint({body.x + body.w * 0.5f, body.y + body.h * 0.5f});
        const auto screen = viewportCenter(viewport);
        return {center.x - screen.x, center.y - screen.y};
    }

    void ScenePlaytest::draw(SDL_Renderer* renderer, SDL_Rect viewport) const {
        if (!m_map) {
            return;
        }

        const auto body = m_player.body();
        const auto center = viewportCenter(viewport);
        const Tweny2::Transform2D onScreen{center, m_transform.rotation, m_transform.scale};
        const float halfWidth = body.w * 0.5f;
        const float halfHeight = body.h * 0.5f;
        const SDL_FPoint outline[]{
            onScreen.transformPoint({-halfWidth, -halfHeight}),
            onScreen.transformPoint({halfWidth, -halfHeight}),
            onScreen.transformPoint({halfWidth, halfHeight}),
            onScreen.transformPoint({-halfWidth, halfHeight}),
            onScreen.transformPoint({-halfWidth, -halfHeight}),
        };
        SDL_SetRenderDrawColor(renderer, 255, 195, 121, 255);
        SDL_RenderDrawLinesF(renderer, outline, 5);
        const SDL_FRect backing{center.x - 3, center.y - 3, 7, 7};
        SDL_SetRenderDrawColor(renderer, 17, 24, 33, 255);
        SDL_RenderFillRectF(renderer, &backing);
        const SDL_FRect marker{center.x - 2, center.y - 2, 5, 5};
        SDL_SetRenderDrawColor(renderer, 255, 195, 121, 255);
        SDL_RenderFillRectF(renderer, &marker);
    }
}
