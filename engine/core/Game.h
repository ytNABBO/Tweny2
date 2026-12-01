#pragma once // Prevent this header from being included more than once in the same file

#include <memory>
#include <optional>
#include <SDL2/SDL.h>
#include "Scene.h"
#include "../core/Window.h"
#include "../graphics/Renderer.h"
#include "../input/Input.h"
#include "../assets/AssetManager.h"
#include "../graphics/Texture.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Main engine class — handles init, loop, and shutdown
    class Game {
        public:
            Game() = default;
            virtual ~Game();
            Game(const Game&) = delete;
            Game& operator=(const Game&) = delete;

            bool init(const char* title, int width, int height); // Initializes SDL, window, renderer, and input (returns false if already initialized or on failure)
            
            void run(); // Starts the game loop — runs until running is false
            
            void quit() { m_running = false;} // Stops the game loop
            
            void shutdown(); // Releases resources after the current callback returns if called during run()

            // Replace the active scene at the start of the next frame. Pass nullptr to clear it.
            void setScene(std::unique_ptr<Scene> scene);

            void setBackgroundColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { m_renderer.setBackgroundColor(r, g, b, a); } // Sets the background color (optional alpha, default 255)

        protected:
            // Games without an active scene use these frame callbacks.
            virtual void onUpdate(float deltaTime) {}
            virtual void onRender() {}

            Window m_window; // SDL window
            Renderer m_renderer; // SDL renderer
            Input m_input; // Keyboard input
            AssetManager m_assets; // Handles texture loading and caching

        private:
            void runFrames();

            std::unique_ptr<Scene> m_scene;
            std::optional<std::unique_ptr<Scene>> m_nextScene;
            bool m_sdlInitialized = false;
            bool m_running = false; // Controls whether the game loop should continue
            bool m_runActive = false;
            bool m_shutdownRequested = false;

            static constexpr float TARGET_FPS  = 60.0f;
            static constexpr float FRAME_TIME  = 1000.0f / TARGET_FPS;
    };
}
