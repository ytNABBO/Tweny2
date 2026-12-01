#include <filesystem>
#include <iostream>
#include <memory>
#include <SDL2/SDL.h>

#include "../engine/core/Game.h"
#include "../engine/graphics/Animation.h"
#include "../engine/graphics/Tilemap.h"
#include "../engine/graphics/Camera.h"
#include "../engine/physics/Collision.h"

// -------------------------------------------------------
// MyGame — the specific game built on top of Tweny2
// -------------------------------------------------------
struct Player {
    float x = 400.0f;
    float y = 300.0f;
    float speed = 200.0f;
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
            const auto assetDirectory = std::filesystem::u8path(basePath.get()) / "assets";

            // Load the walk spritesheet
            if (!m_assets.loadTexture(m_renderer.get(), "player_walk",
                                      (assetDirectory / "player_walk.png").u8string())) {
                return false;
            }

            // Configure the animation — 4 frames, 0.15s per frame
            m_walkAnim.setup(m_assets.getTexture("player_walk"), 4, 0.15f);
            // Load the tileset and map
            if (!m_assets.loadTexture(m_renderer.get(), "tileset",
                                      (assetDirectory / "tileset.png").u8string())) {
                return false;
            }
            
            if (!m_tilemap.load((assetDirectory / "Map.txt").u8string(), m_assets.getTexture("tileset"), 32, 3)) {
                return false;
            }
            
            m_camera.setup(800, 600, m_tilemap.getWidthPixels(), m_tilemap.getHeightPixels(), 5.0f); // Setup the camera

            return true;
        }
        void onUpdate(float deltaTime) override {
            float prevX = m_player.x;
            float prevY = m_player.y;
            float moveX = 0.0f;
            float moveY = 0.0f;

            // Horizontal movement — last-input-wins
            SDL_Scancode hKey = m_input.lastPressed(SDL_SCANCODE_A, SDL_SCANCODE_D);
            if (hKey == SDL_SCANCODE_A) {
                moveX -= m_player.speed * deltaTime;
            }
            if (hKey == SDL_SCANCODE_D) {
                moveX += m_player.speed * deltaTime;
            }

            // Vertical movement — last-input-wins
            SDL_Scancode vKey = m_input.lastPressed(SDL_SCANCODE_W, SDL_SCANCODE_S);
            if (vKey == SDL_SCANCODE_W) {
                moveY -= m_player.speed * deltaTime;
            }
            if (vKey == SDL_SCANCODE_S) {
                moveY += m_player.speed * deltaTime;
            }

            // Apply X and check collision with tilemap
            m_player.x += moveX;
            m_player.x = SDL_clamp(m_player.x, 0.0f, (float)(m_tilemap.getWidthPixels() - 64));
            if (m_tilemap.collides(m_player.x, prevY, 64.0f, 96.0f)) {
                m_player.x = prevX;
            }

            // Apply Y and check collision with tilemap
            m_player.y += moveY;
            m_player.y = SDL_clamp(m_player.y, 0.0f, (float)(m_tilemap.getHeightPixels() - 96));
            if (m_tilemap.collides(m_player.x, m_player.y, 64.0f, 96.0f)) {
                m_player.y = prevY;
            }

            // Animate only if the player is moving
            if (moveX != 0.0f || moveY != 0.0f) {
                m_walkAnim.setPaused(false);
            } else {
                m_walkAnim.setPaused(true);
            }

            m_walkAnim.update(deltaTime);
            
            m_camera.update(m_player.x + 32.0f, m_player.y + 48.0f, deltaTime); // Update camera — follows the player center
        }

        void onRender() override {
            m_tilemap.draw(m_renderer.get(), m_camera.getOffsetX(), m_camera.getOffsetY());
            m_walkAnim.draw(m_renderer.get(), m_player.x - m_camera.getOffsetX(), m_player.y - m_camera.getOffsetY());
        }
        
    private:
        Player m_player;
        Tweny2::Animation m_walkAnim; // Walk animation
        Tweny2::Tilemap m_tilemap; // Game map
        Tweny2::Camera m_camera; // Game camera
};

// -------------------------------------------------------
// MAIN
// -------------------------------------------------------
int main(int argc, char* argv[]) {
    MyGame game;
    if (!game.init("Tweny2", 800, 600)) {
        return 1;
    }
    game.run();
    return 0;
}
