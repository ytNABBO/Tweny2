#include "Game.h"
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    Game::~Game() {
        shutdown();
    }

    bool Game::init(const char* title, int width, int height) {
        if (m_sdlInitialized) {
            return false;
        }

        // Initialize SDL with video and audio
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
            std::cerr << "SDL_Init error: " << SDL_GetError() << "\n";
            SDL_Quit();
            return false;
        }
        m_sdlInitialized = true;

        if (!m_window.create(title, width, height) || !m_renderer.create(m_window)) {
            shutdown();
            return false;
        }

        m_renderer.setBackgroundColor(0, 0, 0); // Black background color
        
        m_running = true;

        std::cout << "Tweny2 initialized.\n";
        return true;
    }

    void Game::run() {
        Uint64 lastTime = SDL_GetPerformanceCounter(); // Previous frame time
        const Uint64 perfFreq = SDL_GetPerformanceFrequency(); // Number of "ticks" per second (used to calculate deltaTime)

        // -------------------------------------------------------
        // GAME LOOP
        // -------------------------------------------------------
        while (m_running) {

            // Calculate deltaTime in seconds
            Uint64 now = SDL_GetPerformanceCounter(); // Current time
            float deltaTime = static_cast<float>(now - lastTime) / static_cast<float>(perfFreq); // Elapsed time in seconds
            lastTime = now; // Update lastTime for the next frame

            // Limit deltaTime to avoid jumps if the game lags
            if (deltaTime > 0.05f) {
                deltaTime = 0.05f;
            }
            
            m_input.update(m_running); // Read input — updates key state and checks for closure
            
            onUpdate(deltaTime); // Update logic — overridden by the derived class (the game)
            if (!m_sdlInitialized) {
                break;
            }

            // Draw — clears the frame, calls onRender(), presents the frame
            m_renderer.clear(); 
            onRender();
            if (!m_sdlInitialized) {
                break;
            }
            m_renderer.present();

            // Frame cap — waits if the frame was too fast
            float elapsed = static_cast<float>(SDL_GetPerformanceCounter() - now) / static_cast<float>(perfFreq) * 1000.0f;

            if (elapsed < FRAME_TIME) {
                SDL_Delay(static_cast<Uint32>(FRAME_TIME - elapsed));
            }
        }

        shutdown();
    }

    void Game::shutdown() {
        if (!m_sdlInitialized) {
            return;
        }

        m_running = false;

        // Cleanup in reverse order of creation
        m_assets.clear();
        m_renderer.destroy();
        m_window.destroy();
        SDL_Quit();
        m_sdlInitialized = false;
        m_input = {};

        std::cout << "Tweny2 closed.\n";
    }
}
