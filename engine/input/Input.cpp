#include "Input.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    namespace {
        bool isValidKey(SDL_Scancode key) {
            return key > SDL_SCANCODE_UNKNOWN && key < SDL_NUM_SCANCODES;
        }
    }

    void Input::update(bool& running) {
        for (auto& key : m_keys) {
            key.pressed = false;
            key.released = false;
        }

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_QUIT:
                    running = false;
                    break;

                case SDL_KEYDOWN: {
                    SDL_Scancode key = event.key.keysym.scancode;
                    if (key == SDL_SCANCODE_ESCAPE) {
                        running = false;
                    }
                    if (event.key.repeat == 0 && isValidKey(key) && !m_keys[key].down) {
                        m_keys[key].down = true;
                        m_keys[key].pressed = true;
                        m_keys[key].pressOrder = ++m_pressCount;
                    }
                    break;
                }

                case SDL_KEYUP: {
                    SDL_Scancode key = event.key.keysym.scancode;
                    if (isValidKey(key)) {
                        releaseKey(m_keys[key]);
                    }
                    break;
                }

                case SDL_WINDOWEVENT:
                    if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                        for (auto& key : m_keys) {
                            releaseKey(key);
                        }
                    }
                    break;
            }
        }
    }

    void Input::releaseKey(KeyState& key) {
        if (key.down) {
            key.down = false;
            key.released = true;
        }
    }

    bool Input::isKeyDown(SDL_Scancode key) const {
        return isValidKey(key) && m_keys[key].down;
    }

    SDL_Scancode Input::lastPressed(SDL_Scancode keyA, SDL_Scancode keyB) const {
        if (!isKeyDown(keyA)) {
            return isKeyDown(keyB) ? keyB : SDL_SCANCODE_UNKNOWN;
        }
        if (!isKeyDown(keyB)) {
            return keyA;
        }

        return m_keys[keyA].pressOrder > m_keys[keyB].pressOrder ? keyA : keyB;
    }

    bool Input::bindAction(std::string_view action, SDL_Scancode key) {
        if (action.empty() || !isValidKey(key)) {
            return false;
        }

        m_actions.insert_or_assign(std::string(action), key);
        return true;
    }

    SDL_Scancode Input::actionKey(std::string_view action) const {
        auto binding = m_actions.find(action);
        return binding == m_actions.end() ? SDL_SCANCODE_UNKNOWN : binding->second;
    }

    bool Input::isActionDown(std::string_view action) const {
        return isKeyDown(actionKey(action));
    }

    bool Input::wasActionPressed(std::string_view action) const {
        SDL_Scancode key = actionKey(action);
        return isValidKey(key) && m_keys[key].pressed;
    }

    bool Input::wasActionReleased(std::string_view action) const {
        SDL_Scancode key = actionKey(action);
        return isValidKey(key) && m_keys[key].released;
    }

    int Input::actionAxis(std::string_view negativeAction, std::string_view positiveAction) const {
        SDL_Scancode negative = actionKey(negativeAction);
        SDL_Scancode positive = actionKey(positiveAction);
        SDL_Scancode key = lastPressed(negative, positive);
        if (key == SDL_SCANCODE_UNKNOWN || negative == positive) {
            return 0;
        }
        return key == negative ? -1 : 1;
    }
}
