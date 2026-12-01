#include "Window.h"
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool Window::create(const std::string& title, int width, int height) {
        m_window = SDL_CreateWindow(
            title.c_str(), // SDL wants a const char*, .c_str() converts from string to const char*
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            width,
            height,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE // Shows the window immediately and allows resizing
        );

        // Check if creation failed
        if (!m_window) {
            std::cerr << "Window::create error: " << SDL_GetError() << "\n";
            return false;
        }

        // Save dimensions for future use
        m_width  = width;
        m_height = height;

        return true;
    }

    void Window::destroy() {
        if (m_window) {
            SDL_DestroyWindow(m_window); 
            m_window = nullptr; // Nulls the pointer after destruction
        }
    }

    SDL_Window* Window::get() const {
        return m_window;
    }

    bool Window::isValid() const {
        return m_window != nullptr;
    }
}