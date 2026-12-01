#pragma once // Prevent this header from being included more than once in the same file

#include <SDL2/SDL.h>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    // Handles the keyboard — updates key state every frame
    class Input {
        public:
            void update(bool& running);  // Processes all events in the queue — should be called every frame
            
            bool isKeyDown(SDL_Scancode key) const; // Returns true if the key is held
            
            SDL_Scancode lastPressed(SDL_Scancode keyA, SDL_Scancode keyB) const; // Returns the last key pressed between the two

            // Assign one key to an action, replacing any previous binding for that name.
            // Return false for an empty name or invalid scancode.
            bool bindAction(std::string_view action, SDL_Scancode key);

            bool isActionDown(std::string_view action) const;
            // A key tapped within one update can report both transitions.
            bool wasActionPressed(std::string_view action) const;
            bool wasActionReleased(std::string_view action) const;

            // Return -1 for the negative action, +1 for the positive action, or 0 for neutral.
            // If both actions are held, the most recently pressed key wins.
            int actionAxis(std::string_view negativeAction, std::string_view positiveAction) const;

        private:
            struct KeyState {
                bool down = false;
                bool pressed = false;
                bool released = false;
                std::uint64_t pressOrder = 0;
            };

            static void releaseKey(KeyState& key);
            SDL_Scancode actionKey(std::string_view action) const;

            std::array<KeyState, SDL_NUM_SCANCODES> m_keys{};
            std::map<std::string, SDL_Scancode, std::less<>> m_actions;
            std::uint64_t m_pressCount = 0;
    };
}
