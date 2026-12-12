#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include "Texture.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles animation from spritesheet — advances frames based on time
    class Animation {
        public:
            // Configure the animation
            // texture — the spritesheet to read frames from
            // frameCount — number of frames in the spritesheet
            // frameTime  — seconds per frame
            void setup(Texture* texture, int frameCount, float frameTime);
            
            void update(float deltaTime); // Updates the timer and advances to the next frame if needed
            
            void draw(SDL_Renderer* renderer, float x, float y); // Draws the current frame at position (x, y)
            
            void reset(); // Resets the animation to the first frame
            
            void setPaused(bool paused) { m_paused = paused; } // Pauses or resumes the animation
            int currentFrame() const { return m_currentFrame; }
        
        private:
            Texture* m_texture = nullptr; // Spritesheet to read frames from
            int m_frameCount = 1; // Total number of frames
            int m_currentFrame = 0; // Current frame
            float m_frameTime = 0.15f; // Seconds per frame
            double m_elapsedInCycle = 0.0;
            bool m_paused = false; // If true, animation does not advance
    };
}
