#include "Texture.h"
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool Texture::load(SDL_Renderer* renderer, const std::string& path) {
        destroy(); // Destroys the previous texture if it exists
        
        SDL_Surface* surface = IMG_Load(path.c_str()); // IMG_Load loads the image from disk and converts it to an SDL_Surface (CPU)
        
        // Check if image loading succeeded
        if (!surface) {
            std::cerr << "Texture::load error: " << IMG_GetError() << "\n";
            return false;
        }

        // SDL_CreateTextureFromSurface converts the Surface to a Texture (GPU)
        // Textures are faster to draw because they live in GPU memory
        m_texture = SDL_CreateTextureFromSurface(renderer, surface);
        
        SDL_FreeSurface(surface); // The surface is no longer needed after creating the texture

        // Check if texture creation succeeded
        if (!m_texture) {
            std::cerr << "Texture::load SDL_CreateTextureFromSurface error: " << SDL_GetError() << "\n";
            return false;
        }
        
        SDL_QueryTexture(m_texture, nullptr, nullptr, &m_width, &m_height); // Saves the texture dimensions

        return true;
    }

    void Texture::draw(SDL_Renderer* renderer, float x, float y) {
        SDL_FRect dst = { x, y, (float)m_width, (float)m_height };
        SDL_RenderCopyF(renderer, m_texture, nullptr, &dst);
    }

    void Texture::drawScaled(SDL_Renderer* renderer, float x, float y, float w, float h) {
        SDL_FRect dst = { x, y, w, h };
        SDL_RenderCopyF(renderer, m_texture, nullptr, &dst);
    }

    void Texture::destroy() {
        if (m_texture) {
            SDL_DestroyTexture(m_texture);
            m_texture = nullptr; // Nulls the pointer after destruction
            m_width   = 0;
            m_height  = 0;
        }
    }
}