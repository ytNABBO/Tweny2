#include "AssetManager.h"
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    Texture* AssetManager::loadTexture(SDL_Renderer* renderer, const std::string& name, const std::string& path) {
        // Return the cached texture if it has already been loaded
        auto it = m_textures.find(name);
        if (it != m_textures.end()) {
            std::cout << "AssetManager: texture '" << name << "' is already cached\n";
            return &it->second;
        }

        // Load the uncached texture from disk
        Texture texture;
        if (!texture.load(renderer, path)) {
            std::cerr << "AssetManager: could not load '" << path << "'\n";
            return nullptr;
        }

        // Cache the texture and return a pointer to it
        m_textures[name] = std::move(texture);

        return &m_textures[name];
    }

    Texture* AssetManager::getTexture(const std::string& name) {
        // Return the texture if it is in the cache
        auto it = m_textures.find(name);
        if (it != m_textures.end()) {
            return &it->second;
        }

        std::cerr << "AssetManager: texture '" << name << "' was not found in the cache\n";
        return nullptr;
    }
    
    void AssetManager::clear() {
        // Destroy all textures and empty the cache
        for (auto& pair : m_textures) {
            pair.second.destroy();
        }

        m_textures.clear();
    }
}
