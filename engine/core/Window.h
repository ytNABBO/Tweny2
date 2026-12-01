#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <string>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles the SDL window — creation, destruction, and internal pointer access
    class Window {
        public:
            bool create(const std::string& title, int width, int height); // Creates the window with title, width, and height (returns false if creation fails)

            void destroy(); // Destroys the window and frees memory

            SDL_Window* get() const; // Returns the SDL window pointer (used by the Renderer)

            bool isValid() const; // Returns true if the window was created correctly

        private:
            SDL_Window* m_window = nullptr; // SDL window pointer (nullptr = not created)
            int m_width  = 0;
            int m_height = 0;
    };

    }