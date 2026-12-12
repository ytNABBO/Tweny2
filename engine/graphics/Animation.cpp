#include "Animation.h"
#include <algorithm>
#include <cmath>

// Avoid name conflicts with other libraries
namespace Tweny2 {
    void Animation::setup(Texture* texture, int frameCount, float frameTime) {
        m_texture = texture;
        m_frameCount = frameCount;
        m_frameTime = frameTime;
        reset();
    }

    void Animation::update(float deltaTime) {
        if (m_paused || !m_texture || m_frameCount <= 1 || !std::isfinite(m_frameTime) || m_frameTime <= 0.0f ||
            !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
            return;
        }

        const double duration = static_cast<double>(m_frameTime) * m_frameCount;
        const double elapsed = std::fmod(deltaTime, duration);
        m_elapsedInCycle = std::fmod(m_elapsedInCycle + elapsed, duration);
        m_currentFrame = static_cast<int>(std::min(m_elapsedInCycle / m_frameTime, static_cast<double>(m_frameCount - 1)));
    }

    void Animation::draw(SDL_Renderer* renderer, float x, float y) {
        if (!renderer || !m_texture || !m_texture->isValid() || m_frameCount <= 0) {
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
        m_elapsedInCycle = 0.0;
    }
}
