#include "Renderer.h"
#include <iostream>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    bool Renderer::create(Window& window) {
        m_renderer = SDL_CreateRenderer(
            window.get(),
            -1, // Use the first available driver
            SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC // Use GPU and sync with monitor refresh
        );

        // Check if creation failed
        if (!m_renderer) {
            std::cerr << "Renderer::create error: " << SDL_GetError() << "\n";
            return false;
        }

        return true;
    }

    void Renderer::destroy() {
        if (m_renderer) {
            SDL_DestroyRenderer(m_renderer);
            m_renderer = nullptr; // Nulls the pointer after destruction
        }
    }

    void Renderer::clear() {
        SDL_SetRenderDrawColor(m_renderer, m_bgR, m_bgG, m_bgB, m_bgA);
        SDL_RenderClear(m_renderer);
    }

    void Renderer::present() {
        SDL_RenderPresent(m_renderer);
    }

    void Renderer::setBackgroundColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        m_bgR = r;
        m_bgG = g;
        m_bgB = b;
        m_bgA = a;
    }

    void Renderer::setDrawColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        SDL_SetRenderDrawColor(m_renderer, r, g, b, a);
    }

    void Renderer::fillRect(float x, float y, float w, float h) {
        SDL_FRect rect = { x, y, w, h }; // Creates a rectangle with the specified coordinates and dimensions
        SDL_RenderFillRectF(m_renderer, &rect);
    }
}