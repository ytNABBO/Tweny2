#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Controls the game view and follows the player using linear interpolation
    class Camera {
        public:
            // Configure the camera
            // screenW, screenH — screen dimensions
            // worldW, worldH — world dimensions in pixels
            // smoothSpeed — follow speed
            void setup(int screenW, int screenH, int worldW, int worldH, float smoothSpeed = 5.0f);
            
            // Update the camera by interpolating toward the target
            // targetX, targetY — position of the player's center
            void update(float targetX, float targetY, float deltaTime);
            
            float getOffsetX() const { return m_x; } // Returns the horizontal camera offset for drawing
            
            float getOffsetY() const { return m_y; } // Returns the vertical camera offset for drawing

        private:
            // Current camera position (top-left corner)
            float m_x = 0.0f;
            float m_y = 0.0f;

            int m_screenW = 800; // Screen width
            int m_screenH = 600; // Screen height
            int m_worldW = 0; // World width in pixels
            int m_worldH = 0; // World height in pixels
            float m_smoothSpeed = 5.0f; // Follow speed
    };
}