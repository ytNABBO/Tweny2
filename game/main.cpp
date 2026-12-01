#include <filesystem>
#include <iostream>
#include <memory>
#include <utility>
#include <SDL2/SDL.h>

#include "core/Game.h"
#include "core/Scene.h"
#include "graphics/Animation.h"
#include "graphics/Camera.h"
#include "graphics/Tilemap.h"
#include "physics/Collision.h"

class DemoScene final : public Tweny2::Scene {
    public:
        DemoScene(Tweny2::Renderer& renderer, const Tweny2::Input& input)
            : m_renderer(renderer), m_input(input) {}

        bool init(Tweny2::AssetManager& assets, int width, int height) {
            // CMake copies the assets next to the executable.
            const std::unique_ptr<char, decltype(&SDL_free)> basePath(SDL_GetBasePath(), SDL_free);
            if (!basePath) {
                std::cerr << "Could not locate the demo assets: " << SDL_GetError() << "\n";
                return false;
            }
            const auto assetDirectory = std::filesystem::u8path(basePath.get()) / "assets";

            auto* walkTexture = assets.loadTexture(m_renderer.get(), "player_walk",
                                                   (assetDirectory / "player_walk.png").u8string());
            if (!walkTexture) {
                return false;
            }
            m_walkAnim.setup(walkTexture, 4, 0.15f);

            auto* tileset = assets.loadTexture(m_renderer.get(), "tileset",
                                               (assetDirectory / "tileset.png").u8string());
            if (!tileset || !m_tilemap.load((assetDirectory / "Map.txt").u8string(), tileset, 32, 3)) {
                return false;
            }
            m_camera.setup(width, height, m_tilemap.getWidthPixels(), m_tilemap.getHeightPixels(), 5.0f);
            return true;
        }

        void update(float deltaTime) override {
            const float distance = PLAYER_SPEED * deltaTime;
            const float moveX = m_input.actionAxis("move_left", "move_right") * distance;
            const float moveY = m_input.actionAxis("move_up", "move_down") * distance;
            Tweny2::moveWithTilemap(m_player, moveX, moveY, m_tilemap);

            m_walkAnim.setPaused(moveX == 0.0f && moveY == 0.0f);
            m_walkAnim.update(deltaTime);
            m_camera.update(m_player.x + m_player.w / 2.0f, m_player.y + m_player.h / 2.0f, deltaTime);
        }

        void render() override {
            const float cameraX = m_camera.getOffsetX();
            const float cameraY = m_camera.getOffsetY();
            m_tilemap.draw(m_renderer.get(), cameraX, cameraY);
            m_walkAnim.draw(m_renderer.get(), m_player.x - cameraX, m_player.y - cameraY);
        }

    private:
        static constexpr float PLAYER_SPEED = 200.0f;

        Tweny2::Renderer& m_renderer;
        const Tweny2::Input& m_input;
        Tweny2::AABB m_player{400.0f, 300.0f, 64.0f, 96.0f};
        Tweny2::Animation m_walkAnim;
        Tweny2::Tilemap m_tilemap;
        Tweny2::Camera m_camera;
};

class MyGame : public Tweny2::Game {
    public:
        bool init(const char* title, int width, int height) {
            if (!Tweny2::Game::init(title, width, height)) {
                return false;
            }

            auto scene = std::make_unique<DemoScene>(m_renderer, m_input);
            if (!scene->init(m_assets, width, height)) {
                return false;
            }

            m_input.bindAction("move_left", SDL_SCANCODE_A);
            m_input.bindAction("move_right", SDL_SCANCODE_D);
            m_input.bindAction("move_up", SDL_SCANCODE_W);
            m_input.bindAction("move_down", SDL_SCANCODE_S);
            setScene(std::move(scene));
            return true;
        }
};

int main(int argc, char* argv[]) {
    MyGame game;
    if (!game.init("Tweny2", 800, 600)) {
        return 1;
    }
    game.run();
    return 0;
}
