#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <string>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles loading and drawing a texture to screen
    class Texture {
        public:
            bool load(SDL_Renderer* renderer, const std::string& path); // Loads an image from file (returns false if loading fails)
            
            void draw(SDL_Renderer* renderer, float x, float y); // Draws the texture on screen at (x, y)
           
            void drawScaled(SDL_Renderer* renderer, float x, float y, float w, float h);  // Draws the texture at size (w, h) in pixels
            
            void destroy(); // Destroys the texture and frees its memory
            
            int getWidth()  const { return m_width; } // Returns the texture width in pixels
            
            int getHeight() const { return m_height; } // Returns the texture height in pixels
            
            bool isValid()  const { return m_texture != nullptr; } // Returns true if the texture loaded successfully

            SDL_Texture* getSDLTexture() const { return m_texture; } // Returns the SDL texture pointer (or nullptr if unloaded)

        private:
            SDL_Texture* m_texture = nullptr; // SDL texture pointer (nullptr when unloaded)
            int m_width  = 0; // Width in pixels
            int m_height = 0; // Height in pixels
    };
}