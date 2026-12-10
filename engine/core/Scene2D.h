#pragma once

#include "Node2D.h"
#include "Scene.h"

namespace Tweny2 {
    class Scene2D : public Scene {
    public:
        // The renderer must outlive the scene and its nodes.
        explicit Scene2D(SDL_Renderer* renderer) : m_renderer(renderer) {}

        Node2D& root() { return m_root; }
        const Node2D& root() const { return m_root; }

        // Set the world position that appears at the top-left of the viewport.
        void setViewOffset(SDL_FPoint offset) { m_viewOffset = offset; }

        void update(float deltaTime) override { m_root.updateTree(deltaTime); }
        void render() override { m_root.drawTree(m_renderer, m_viewOffset); }

    private:
        SDL_Renderer* m_renderer;
        SDL_FPoint m_viewOffset{0.0f, 0.0f};
        Node2D m_root;
    };
}
