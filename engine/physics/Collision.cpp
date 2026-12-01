#include "Collision.h"
#include "../graphics/Tilemap.h"
#include <algorithm>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool checkCollision(const AABB& a, const AABB& b) {
        // Any separation along an axis rules out a collision

        // A is entirely to the left of B
        if (a.x + a.w <= b.x) {
            return false;
        }
        // A is entirely to the right of B
        if (a.x >= b.x + b.w) {
            return false;
        }

        // A is entirely above B
        if (a.y + a.h <= b.y) {
            return false;
        }

        // A is entirely below B
        if (a.y >= b.y + b.h) {
            return false;
        }

        return true; // The rectangles overlap on both axes
    }

    void moveWithTilemap(AABB& body, float moveX, float moveY, const Tilemap& tilemap) {
        const float maxX = std::max(0.0f, tilemap.getWidthPixels() - body.w);
        const float maxY = std::max(0.0f, tilemap.getHeightPixels() - body.h);
        body.x = std::clamp(body.x, 0.0f, maxX);
        body.y = std::clamp(body.y, 0.0f, maxY);

        const float nextX = std::clamp(body.x + moveX, 0.0f, maxX);
        if (!tilemap.collides(nextX, body.y, body.w, body.h)) {
            body.x = nextX;
        }

        const float nextY = std::clamp(body.y + moveY, 0.0f, maxY);
        if (!tilemap.collides(body.x, nextY, body.w, body.h)) {
            body.y = nextY;
        }
    }

    void drawAABB(SDL_Renderer* renderer, const AABB& aabb) {
        SDL_SetRenderDrawColor(renderer, 0, 255, 0, 128);
        
        SDL_FRect rect = {
            aabb.x, aabb.y, aabb.w, aabb.h
        };

        SDL_RenderDrawRectF(renderer, &rect); // Draw the rectangle outline
    }
}
