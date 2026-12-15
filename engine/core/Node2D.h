#pragma once

#include <SDL2/SDL.h>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Tweny2 {
    class Scene2D;
    class SceneInstance2D;

    struct Transform2D {
        SDL_FPoint position{0.0f, 0.0f};
        float rotation = 0.0f; // Clockwise degrees in screen coordinates.
        float scale = 1.0f; // Uniform on both axes.

        SDL_FPoint transformPoint(SDL_FPoint point) const;
    };

    class Node2D {
    public:
        Node2D() = default;
        virtual ~Node2D();
        Node2D(const Node2D&) = delete;
        Node2D& operator=(const Node2D&) = delete;
        Node2D(Node2D&&) = delete;
        Node2D& operator=(Node2D&&) = delete;

        void setName(std::string name) { m_name = std::move(name); }
        const std::string& name() const { return m_name; }

        // Find the first direct child with an exact name match.
        Node2D* findChild(std::string_view name);
        const Node2D* findChild(std::string_view name) const;

        Transform2D& localTransform() { return m_transform; }
        const Transform2D& localTransform() const { return m_transform; }
        Transform2D worldTransform() const;

        // Axis-aligned world bounds of the visible drawables in this branch.
        std::optional<SDL_FRect> worldBounds() const;

        // The last visible drawable in this branch covering a world point.
        const Node2D* pick(SDL_FPoint worldPoint) const;

        Node2D* parent() { return m_parent; }
        const Node2D* parent() const { return m_parent; }

        void setVisible(bool visible) { m_visible = visible; }
        bool isVisible() const { return m_visible; }

        // The parent owns the returned node. Tree changes belong between scene passes.
        template<class T, class... Args>
        T& addChild(Args&&... args) {
            if (traversalActive()) {
                throw std::logic_error("Cannot add a node during scene traversal");
            }
            auto child = std::make_unique<T>(std::forward<Args>(args)...);
            auto& result = *child;
            m_children.push_back(std::move(child));
            static_cast<Node2D&>(result).m_parent = this;
            return result;
        }

        // Destroys a direct child and its descendants. Returns false during a scene pass.
        bool removeChild(Node2D& child);

    protected:
        virtual void onUpdate(float) {}
        virtual void onDraw(SDL_Renderer*, const Transform2D&) const {}
        virtual std::optional<SDL_FRect> localBounds() const { return std::nullopt; }
        // Refine a hit that is already inside the drawable's local bounds.
        virtual bool hitTestLocal(SDL_FPoint) const { return true; }

    private:
        friend class Scene2D;
        friend class SceneInstance2D;

        bool traversalActive() const;
        void updateTree(float deltaTime);
        void drawTree(SDL_Renderer* renderer, SDL_FPoint viewOffset, float viewScale) const;
        void updateSubtree(float deltaTime);
        void drawSubtree(SDL_Renderer* renderer, const Transform2D& worldTransform,
                         SDL_FPoint viewOffset, float viewScale) const;
        void includeBounds(const Transform2D& worldTransform, SDL_FPoint& low, SDL_FPoint& high) const;
        const Node2D* pickSubtree(const Transform2D& worldTransform, SDL_FPoint worldPoint) const;
        bool ancestorsVisible() const;

        Node2D* m_parent = nullptr;
        std::string m_name;
        Transform2D m_transform;
        bool m_visible = true;
        mutable bool m_traversing = false;
        std::vector<std::unique_ptr<Node2D>> m_children;
    };
}
