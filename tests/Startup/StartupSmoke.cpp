#include "core/Game.h"

#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
    constexpr int WIDTH = 64;
    constexpr int HEIGHT = 64;
    constexpr int SKIP = 77;

    bool hasOffscreenAcceleration() {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cout << "Offscreen video unavailable: " << SDL_GetError() << '\n';
            SDL_Quit();
            return false;
        }

        SDL_Window* window = SDL_CreateWindow("Offscreen rendering probe", SDL_WINDOWPOS_CENTERED,
                                              SDL_WINDOWPOS_CENTERED, WIDTH, HEIGHT,
                                              SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
        SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1,
            SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
        bool available = renderer != nullptr;
        if (available) {
            SDL_DestroyRenderer(renderer);
        } else {
            std::cout << "Offscreen accelerated rendering unavailable: " << SDL_GetError() << '\n';
        }
        if (window) {
            SDL_DestroyWindow(window);
        }
        SDL_Quit();
        return available;
    }

    struct SceneCalls {
        int updates = 0;
        int renders = 0;
        bool destroyedWithVideo = false;
    };

    class SmokeScene : public Tweny2::Scene {
    public:
        SmokeScene(Tweny2::Game& game, SceneCalls& calls, SceneCalls* nextCalls = nullptr)
            : m_game(game), m_calls(calls), m_nextCalls(nextCalls) {}

        ~SmokeScene() override {
            m_calls.destroyedWithVideo = SDL_WasInit(SDL_INIT_VIDEO) != 0;
        }

        void update(float) override {
            ++m_calls.updates;
            if (m_nextCalls) {
                m_game.setScene(std::make_unique<SmokeScene>(m_game, *m_nextCalls));
            }
        }

        void render() override {
            ++m_calls.renders;
            if (!m_nextCalls) {
                m_game.quit();
            }
        }

    private:
        Tweny2::Game& m_game;
        SceneCalls& m_calls;
        SceneCalls* m_nextCalls;
    };

    class SmokeGame : public Tweny2::Game {
    public:
        bool hasWindowAndRenderer() const { return m_window.isValid() && m_renderer.isValid(); }
        bool releasedWindowAndRenderer() const { return !m_window.isValid() && !m_renderer.isValid(); }

    protected:
        void onUpdate(float) override { quit(); }
    };

    int fail(const char* message) {
        std::cerr << "Startup smoke check failed: " << message << '\n';
        return EXIT_FAILURE;
    }
}

int main(int, char**) {
    if (!hasOffscreenAcceleration()) {
        return SKIP;
    }

    SceneCalls first;
    SceneCalls second;
    SmokeGame game;
    if (!game.init("Tweny2 startup smoke check", WIDTH, HEIGHT) || !game.hasWindowAndRenderer()) {
        return fail("engine startup failed after a successful SDL rendering probe");
    }

    game.setScene(std::make_unique<SmokeScene>(game, first, &second));
    game.run();

    if (first.updates != 1 || first.renders != 1 || second.updates != 1 || second.renders != 1) {
        return fail("both scenes must receive exactly one update and render");
    }
    if (!first.destroyedWithVideo || !second.destroyedWithVideo) {
        return fail("scene destruction must run before video shutdown");
    }
    if (!game.releasedWindowAndRenderer() || SDL_WasInit(0) != 0) {
        return fail("the window, renderer, or SDL subsystem was left active");
    }

    return EXIT_SUCCESS;
}
