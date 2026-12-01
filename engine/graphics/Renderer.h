#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include "../core/Window.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
// Handles drawing to screen — renderer creation, frame clearing, presentation
class Renderer {
    public:
        bool create(Window& window); // Creates the renderer connected to the window (returns false if creation fails)
        
        void destroy(); // Destroys the renderer and frees memory
        
        void clear(); // Clears the current frame with the background color
        
        void present(); // Swaps the back buffer with the visible buffer
        
        void setBackgroundColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255); // Sets the background color (R, G, B, Alpha)
        
        void setDrawColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255); // Sets the current drawing color (R, G, B, Alpha)
        
        void fillRect(float x, float y, float w, float h); // Draws a filled rectangle
        
        // Returns the SDL renderer pointer
        SDL_Renderer* get() const { return m_renderer;}
        
        // Returns true if the renderer was created correctly
        bool isValid() const { return m_renderer != nullptr; }

    private:
        SDL_Renderer* m_renderer = nullptr; // SDL renderer pointer (nullptr = not created)
        uint8_t m_bgR = 0; // Red
        uint8_t m_bgG = 0; // Green
        uint8_t m_bgB = 0; // Blue
        uint8_t m_bgA = 255; // Alpha
    };
}