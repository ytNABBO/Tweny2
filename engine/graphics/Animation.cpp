#include "Animation.h"

// Avoid name conflicts with other libraries
namespace Tweny2 {
    void Animation::setup(Texture* texture, int frameCount, float frameTime) {
        m_texture = texture;
        m_frameCount = frameCount;
        m_frameTime = frameTime;
        m_currentFrame = 0;
        m_timer = 0.0f;
    }

    void Animation::update(float deltaTime) {
        // If animation is paused or there is no texture, do nothing
        if (m_paused || !m_texture) {
            return;
        }

        m_timer += deltaTime;

        // When timer exceeds frameTime, advance to next frame
        if (m_timer >= m_frameTime) {
            m_timer = 0.0f;
            m_currentFrame = (m_currentFrame + 1) % m_frameCount; // % frameCount to return to first frame after last
        }
    }

    void Animation::draw(SDL_Renderer* renderer, float x, float y) {
        // If there is no texture, draw nothing
        if (!m_texture) {
            return;
        }

        // Width of a single frame = total width / number of frames
        int frameWidth = m_texture->getWidth() / m_frameCount;
        int frameHeight = m_texture->getHeight();

        // The spritesheet crop corresponding to the current frame
        SDL_Rect srcRect = {
            m_currentFrame * frameWidth, // x = current frame * frame width
            0,
            frameWidth,
            frameHeight
        };

        // Where to draw on screen
        SDL_FRect dstRect = {
            x,
            y,
            (float)frameWidth,
            (float)frameHeight
        };
        
        SDL_RenderCopyF(renderer, m_texture->getSDLTexture(), &srcRect, &dstRect);
    }

    void Animation::reset() {
        m_currentFrame = 0;
        m_timer = 0.0f;
    }
}