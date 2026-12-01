#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles the keyboard — updates key state every frame
    class Input {
        public:
            void update(bool& running);  // Processes all events in the queue — should be called every frame
            
            bool isKeyDown(SDL_Scancode key) const { return m_keys[key]; } // Returns true if the key is pressed right now
            
            SDL_Scancode lastPressed(SDL_Scancode keyA, SDL_Scancode keyB) const; // Returns the last key pressed between the two

        private:
            bool m_keys[SDL_NUM_SCANCODES] = {}; // State of every key — true = pressed
            int m_order[SDL_NUM_SCANCODES] = {}; // Press order — higher number = pressed more recently
            int m_counter = 0;                   // Global counter — increases on every key press
    };
}