#pragma once

#include "Node2D.h"
#include "Scene.h"

#include <cmath>

namespace Tweny2 {
    class Scene2D : public Scene {
    public:
        // The renderer must outlive the scene and its nodes.
        explicit Scene2D(SDL_Renderer* renderer) : m_renderer(renderer) {}

        Node2D& root() { return m_root; }
        const Node2D& root() const { return m_root; }

        // Set the world position that appears at the top-left of the viewport.
        void setViewOffset(SDL_FPoint offset) { m_viewOffset = offset; }
        // Positive finite scale maps world units to viewport pixels. It defaults to one pixel per unit.
        void setViewScale(float scale) {
            if (scale > 0.0f && std::isfinite(scale)) {
                m_viewScale = scale;
            }
        }

        void update(float deltaTime) override { m_root.updateTree(deltaTime); }
        void render() override { m_root.drawTree(m_renderer, m_viewOffset, m_viewScale); }

    private:
        SDL_Renderer* m_renderer;
        SDL_FPoint m_viewOffset{0.0f, 0.0f};
        float m_viewScale = 1.0f;
        Node2D m_root;
    };
}
