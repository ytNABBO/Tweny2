#include "Camera.h"
#include <algorithm>

namespace Tweny2 {
    void Camera::setup(int screenW, int screenH, int worldW, int worldH, float smoothSpeed) {
        m_screenW = std::max(1, screenW);
        m_screenH = std::max(1, screenH);
        m_worldW = std::max(0, worldW);
        m_worldH = std::max(0, worldH);
        m_smoothSpeed = smoothSpeed;
        m_x = 0.0f;
        m_y = 0.0f;
    }

    void Camera::setViewportSize(int width, int height) {
        if (width <= 0 || height <= 0) {
            return;
        }

        m_screenW = width;
        m_screenH = height;
        clampOffsets();
    }

    void Camera::snapTo(float targetX, float targetY) {
        m_x = targetX - m_screenW / 2.0f;
        m_y = targetY - m_screenH / 2.0f;
        clampOffsets();
    }

    void Camera::update(float targetX, float targetY, float deltaTime) {
        // Calculate the position that centers the player on screen
        float idealX = targetX - m_screenW / 2.0f;
        float idealY = targetY - m_screenH / 2.0f;

        // Move the camera gradually toward that position
        float blend = std::clamp(m_smoothSpeed * deltaTime, 0.0f, 1.0f);
        m_x += (idealX - m_x) * blend;
        m_y += (idealY - m_y) * blend;
        clampOffsets();
    }

    void Camera::clampOffsets() {
        float maxX = static_cast<float>(std::max(0, m_worldW - m_screenW));
        float maxY = static_cast<float>(std::max(0, m_worldH - m_screenH));
        m_x = std::clamp(m_x, 0.0f, maxX);
        m_y = std::clamp(m_y, 0.0f, maxY);
    }
}
