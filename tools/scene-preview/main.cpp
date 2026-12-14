#include <SDL2/SDL.h>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include "assets/Scene2DAsset.h"
#include "core/Game.h"

namespace {
    constexpr float PAN_SPEED = 360.0f;
    constexpr int WINDOW_WIDTH = 960;
    constexpr int WINDOW_HEIGHT = 640;

    void showUsage(std::ostream& output) {
        output << "Usage: Tweny2ScenePreview <file.tweny2scene>\n"
               << "Use arrow keys to pan, Home to reset, R to reload, and Escape to close.\n";
    }

    class ScenePreview final : public Tweny2::Scene {
    public:
        ScenePreview(std::filesystem::path source, SDL_Renderer* renderer, const Tweny2::Input& input)
            : m_source(std::move(source)), m_renderer(renderer), m_input(input) {}

        bool load(const Tweny2::Scene2DAsset& asset, std::string& error) {
            // A fresh cache lets reload pick up edited textures and preserves the preview on failure.
            auto next = std::make_unique<LoadedScene>();
            next->scene = asset.instantiate(next->assets, m_renderer, error, m_source);
            if (!next->scene) {
                return false;
            }
            m_loaded = std::move(next);
            return true;
        }

        void update(float deltaTime) override {
            if (m_input.wasActionPressed("reload")) {
                Tweny2::Scene2DAsset asset;
                std::string error;
                if (!asset.load(m_source, error) || !load(asset, error)) {
                    std::cerr << "Could not reload scene. " << error << '\n';
                }
            }
            if (m_input.wasActionPressed("reset_view")) {
                m_viewOffset = {};
            } else {
                const float distance = PAN_SPEED * deltaTime;
                m_viewOffset.x += m_input.actionAxis("pan_left", "pan_right") * distance;
                m_viewOffset.y += m_input.actionAxis("pan_up", "pan_down") * distance;
            }
            m_loaded->scene->setViewOffset(m_viewOffset);
            m_loaded->scene->update(deltaTime);
        }

        void render() override { m_loaded->scene->render(); }

    private:
        struct LoadedScene {
            Tweny2::AssetManager assets;
            std::unique_ptr<Tweny2::Scene2D> scene;

            ~LoadedScene() {
                scene.reset();
                assets.clear();
            }
        };

        std::filesystem::path m_source;
        SDL_Renderer* m_renderer;
        const Tweny2::Input& m_input;
        SDL_FPoint m_viewOffset{};
        std::unique_ptr<LoadedScene> m_loaded;
    };

    class PreviewGame final : public Tweny2::Game {
    public:
        bool open(const std::filesystem::path& path) {
            Tweny2::Scene2DAsset asset;
            std::string error;
            if (!asset.load(path, error)) {
                std::cerr << "Could not open scene. " << error << '\n';
                return false;
            }

            const auto title = "Tweny2 Scene Preview | " + path.filename().u8string() +
                               " | Arrows pan | Home reset | R reload | Esc close";
            if (!init(title.c_str(), WINDOW_WIDTH, WINDOW_HEIGHT)) {
                return false;
            }

            auto preview = std::make_unique<ScenePreview>(path, m_renderer.get(), m_input);
            if (!preview->load(asset, error)) {
                std::cerr << "Could not open scene. " << error << '\n';
                return false;
            }
            setBackgroundColor(22, 27, 38);
            m_input.bindAction("pan_left", SDL_SCANCODE_LEFT);
            m_input.bindAction("pan_right", SDL_SCANCODE_RIGHT);
            m_input.bindAction("pan_up", SDL_SCANCODE_UP);
            m_input.bindAction("pan_down", SDL_SCANCODE_DOWN);
            m_input.bindAction("reset_view", SDL_SCANCODE_HOME);
            m_input.bindAction("reload", SDL_SCANCODE_R);
            setScene(std::move(preview));
            return true;
        }
    };
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        showUsage(std::cout);
        return 0;
    }
    if (argc != 2) {
        showUsage(std::cerr);
        return 1;
    }

    try {
        PreviewGame game;
        if (!game.open(std::filesystem::u8path(argv[1]))) {
            return 1;
        }
        game.run();
    } catch (const std::filesystem::filesystem_error& error) {
        std::cerr << "Could not use scene path. " << error.what() << '\n';
        return 1;
    }
    return 0;
}
