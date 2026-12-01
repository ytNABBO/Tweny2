#include "Collision.h"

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
    void drawAABB(SDL_Renderer* renderer, const AABB& aabb) {
        SDL_SetRenderDrawColor(renderer, 0, 255, 0, 128);
        
        SDL_FRect rect = {
            aabb.x, aabb.y, aabb.w, aabb.h
        };

        SDL_RenderDrawRectF(renderer, &rect); // Draw the rectangle outline
    }
}
