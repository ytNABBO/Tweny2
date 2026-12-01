#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    class Tilemap;

    // An axis-aligned bounding box defines an object's hitbox
    struct AABB {
        float x = 0.0f; // Horizontal position of the top-left corner
        float y = 0.0f; // Vertical position of the top-left corner
        float w = 0.0f; // Width
        float h = 0.0f; // Height
    };
    
    bool checkCollision(const AABB& a, const AABB& b); // Return true if the two bounding boxes overlap

    // Clamp to the map bounds and reject movement on each axis that would overlap a solid tile
    void moveWithTilemap(AABB& body, float moveX, float moveY, const Tilemap& tilemap);
    
    void drawAABB(SDL_Renderer* renderer, const AABB& aabb); // Draw the bounding box on screen for debugging
}
