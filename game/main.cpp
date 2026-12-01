#include <cstddef>
#include <filesystem>
#include <functional>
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

constexpr int WINDOW_WIDTH = 800;
constexpr int WINDOW_HEIGHT = 600;
constexpr int TILE_SIZE = 32;

struct DemoRoom {
    const char* mapFile;
    const char* title;
    bool doorOnRight;
};

constexpr DemoRoom ROOMS[] = {
    {"Map.txt", "Tweny2 Sample - Room 1 | WASD to move | East door", true},
    {"Room2.txt", "Tweny2 Sample - Room 2 | WASD to move | West door", false},
};

class DemoScene final : public Tweny2::Scene {
    public:
        DemoScene(Tweny2::Renderer& renderer, const Tweny2::Input& input, std::function<void()> onDoor)
            : m_renderer(renderer), m_input(input), m_onDoor(std::move(onDoor)) {}

        bool init(const DemoRoom& room, const std::filesystem::path& assetDirectory,
                  Tweny2::Texture& walkTexture, Tweny2::Texture& tileset, bool enterThroughDoor) {
            if (!m_tilemap.load((assetDirectory / room.mapFile).u8string(), &tileset, TILE_SIZE, 3)) {
                return false;
            }
            m_tilemap.setSolidTiles({2});
            m_walkAnim.setup(&walkTexture, 4, 0.15f);

            const float doorX = room.doorOnRight ? m_tilemap.getWidthPixels() - DOOR_WIDTH : 0.0f;
            m_door = {doorX, DOOR_Y, DOOR_WIDTH, DOOR_HEIGHT};
            if (enterThroughDoor) {
                m_player.x = room.doorOnRight ? doorX - m_player.w - DOOR_GAP : DOOR_WIDTH + DOOR_GAP;
                m_player.y = DOOR_Y + (DOOR_HEIGHT - m_player.h) / 2.0f;
            }

            m_camera.setup(WINDOW_WIDTH, WINDOW_HEIGHT, m_tilemap.getWidthPixels(), m_tilemap.getHeightPixels());
            syncViewport();
            m_camera.snapTo(m_player.x + m_player.w / 2.0f, m_player.y + m_player.h / 2.0f);
            return true;
        }

        void update(float deltaTime) override {
            const float distance = PLAYER_SPEED * deltaTime;
            const float moveX = m_input.actionAxis("move_left", "move_right") * distance;
            const float moveY = m_input.actionAxis("move_up", "move_down") * distance;
            Tweny2::moveWithTilemap(m_player, moveX, moveY, m_tilemap);

            m_walkAnim.setPaused(moveX == 0.0f && moveY == 0.0f);
            m_walkAnim.update(deltaTime);
            syncViewport();
            m_camera.update(m_player.x + m_player.w / 2.0f, m_player.y + m_player.h / 2.0f, deltaTime);

            const bool wasTouchingDoor = m_touchingDoor;
            m_touchingDoor = Tweny2::checkCollision(m_player, m_door);
            if (m_touchingDoor && !wasTouchingDoor) {
                m_onDoor();
            }
        }

        void render() override {
            const float cameraX = m_camera.getOffsetX();
            const float cameraY = m_camera.getOffsetY();
            m_tilemap.draw(m_renderer.get(), cameraX, cameraY);
            drawDoor(m_door.x - cameraX, m_door.y - cameraY);
            m_walkAnim.draw(m_renderer.get(), m_player.x - cameraX, m_player.y - cameraY);
        }

    private:
        void syncViewport() {
            int width, height;
            if (SDL_GetRendererOutputSize(m_renderer.get(), &width, &height) == 0) {
                m_camera.setViewportSize(width, height);
            }
        }

        void drawDoor(float x, float y) {
            m_renderer.setDrawColor(31, 53, 78);
            m_renderer.fillRect(x, y, DOOR_WIDTH, DOOR_HEIGHT);
            m_renderer.setDrawColor(93, 220, 218);
            m_renderer.fillRect(x + 4.0f, y + 4.0f, DOOR_WIDTH - 8.0f, DOOR_HEIGHT - 8.0f);
            m_renderer.setDrawColor(25, 115, 128);
            m_renderer.fillRect(x + 8.0f, y + 8.0f, DOOR_WIDTH - 16.0f, DOOR_HEIGHT - 16.0f);
        }

        static constexpr float PLAYER_SPEED = 200.0f;
        static constexpr float DOOR_WIDTH = TILE_SIZE;
        static constexpr float DOOR_HEIGHT = TILE_SIZE * 4.0f;
        static constexpr float DOOR_Y = TILE_SIZE * 9.0f;
        static constexpr float DOOR_GAP = TILE_SIZE / 2.0f;

        Tweny2::Renderer& m_renderer;
        const Tweny2::Input& m_input;
        std::function<void()> m_onDoor;
        Tweny2::AABB m_player{400.0f, 300.0f, 64.0f, 96.0f};
        Tweny2::AABB m_door;
        bool m_touchingDoor = false;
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

            // CMake copies the assets next to the executable.
            const std::unique_ptr<char, decltype(&SDL_free)> basePath(SDL_GetBasePath(), SDL_free);
            if (!basePath) {
                std::cerr << "Could not locate the demo assets: " << SDL_GetError() << "\n";
                return false;
            }
            m_assetDirectory = std::filesystem::u8path(basePath.get()) / "assets";

            m_walkTexture = m_assets.loadTexture(m_renderer.get(), "player_walk",
                                                 (m_assetDirectory / "player_walk.png").u8string());
            m_tileset = m_assets.loadTexture(m_renderer.get(), "tileset",
                                             (m_assetDirectory / "tileset.png").u8string());
            if (!m_walkTexture || !m_tileset) {
                return false;
            }

            m_input.bindAction("move_left", SDL_SCANCODE_A);
            m_input.bindAction("move_right", SDL_SCANCODE_D);
            m_input.bindAction("move_up", SDL_SCANCODE_W);
            m_input.bindAction("move_down", SDL_SCANCODE_S);
            return openRoom(0, false);
        }

    private:
        bool openRoom(std::size_t roomIndex, bool enterThroughDoor) {
            auto scene = std::make_unique<DemoScene>(m_renderer, m_input, [this, roomIndex] {
                openRoom(1 - roomIndex, true);
            });
            const DemoRoom& room = ROOMS[roomIndex];
            if (!scene->init(room, m_assetDirectory, *m_walkTexture, *m_tileset, enterThroughDoor)) {
                return false;
            }

            SDL_SetWindowTitle(m_window.get(), room.title);
            setScene(std::move(scene));
            return true;
        }

        std::filesystem::path m_assetDirectory;
        Tweny2::Texture* m_walkTexture = nullptr;
        Tweny2::Texture* m_tileset = nullptr;
};

int main(int argc, char* argv[]) {
    MyGame game;
    if (!game.init("Tweny2 Sample", WINDOW_WIDTH, WINDOW_HEIGHT)) {
        return 1;
    }
    game.run();
    return 0;
}
