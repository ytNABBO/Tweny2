#include "Input.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    void Input::update(bool& running) {
        SDL_Event event;

        // Process all events in the queue
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            }
            
            if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                    running = false;
                }

                m_keys[event.key.keysym.scancode] = true;
                m_order[event.key.keysym.scancode] = ++m_counter; // Update press order — counter increases on every key press
            }
            if (event.type == SDL_KEYUP) {
                m_keys[event.key.keysym.scancode] = false;
                m_order[event.key.keysym.scancode] = 0; // Reset order when key is released
            }
        }
    }

    SDL_Scancode Input::lastPressed(SDL_Scancode keyA, SDL_Scancode keyB) const {
        bool aDown = m_keys[keyA];
        bool bDown = m_keys[keyB];

        // If neither is pressed, return SDL_SCANCODE_UNKNOWN
        if (!aDown && !bDown) {
            return SDL_SCANCODE_UNKNOWN;
        }

        // If only one is pressed, return that one
        if (aDown && !bDown) {
            return keyA;
        }
        if (bDown && !aDown) {
            return keyB;
        }
        
        return (m_order[keyA] > m_order[keyB]) ? keyA : keyB; // Both pressed — return the one pressed more recently
    }
}