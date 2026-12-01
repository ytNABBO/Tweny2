#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <string>
#include <unordered_map>
#include "../graphics/Texture.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Loads and caches textures
    class AssetManager {
        public:
            // Load a texture from disk and cache it by name. Return nullptr if loading fails.
            // If that name is already cached, return a pointer to the existing texture.
            Texture* loadTexture(SDL_Renderer* renderer, const std::string& name, const std::string& path);

            Texture* getTexture(const std::string& name); // Return a cached texture by name, or nullptr if missing

            void clear(); // Destroy the cached textures and free their memory
        
        private:
            std::unordered_map<std::string, Texture> m_textures; // Maps names to textures for average constant-time lookup
    };
}
