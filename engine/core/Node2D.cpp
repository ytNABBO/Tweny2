#include "Node2D.h"

#include <algorithm>
#include <cmath>

namespace Tweny2 {
    namespace {
        Transform2D compose(const Transform2D& parent, const Transform2D& local) {
            return {parent.transformPoint(local.position), parent.rotation + local.rotation,
                    parent.scale * local.scale};
        }

        class TraversalGuard {
        public:
            explicit TraversalGuard(bool& active) : m_active(active) { m_active = true; }
            ~TraversalGuard() { m_active = false; }

            TraversalGuard(const TraversalGuard&) = delete;
            TraversalGuard& operator=(const TraversalGuard&) = delete;

        private:
            bool& m_active;
        };
    }

    SDL_FPoint Transform2D::transformPoint(SDL_FPoint point) const {
        constexpr float RADIANS_PER_DEGREE = 0.017453292519943295f;
        const float radians = std::fmod(rotation, 360.0f) * RADIANS_PER_DEGREE;
        const float sine = std::sin(radians);
        const float cosine = std::cos(radians);
        return {position.x + scale * (point.x * cosine - point.y * sine),
                position.y + scale * (point.x * sine + point.y * cosine)};
    }

    Node2D::~Node2D() {
        m_traversing = true;
        m_children.clear();
    }

    Node2D* Node2D::findChild(std::string_view name) {
        return const_cast<Node2D*>(std::as_const(*this).findChild(name));
    }

    const Node2D* Node2D::findChild(std::string_view name) const {
        const auto found = std::find_if(m_children.begin(), m_children.end(), [&](const auto& child) {
            return child->name() == name;
        });
        return found == m_children.end() ? nullptr : found->get();
    }

    Transform2D Node2D::worldTransform() const {
        return m_parent ? compose(m_parent->worldTransform(), m_transform) : m_transform;
    }

    bool Node2D::removeChild(Node2D& child) {
        if (child.m_parent != this || traversalActive()) {
            return false;
        }
        const auto found = std::find_if(m_children.begin(), m_children.end(), [&](const auto& entry) {
            return entry.get() == &child;
        });
        auto removed = std::move(*found);
        removed->m_parent = nullptr;
        m_children.erase(found);
        return true;
    }

    bool Node2D::traversalActive() const {
        for (auto* node = this; node; node = node->m_parent) {
            if (node->m_traversing) {
                return true;
            }
        }
        return false;
    }

    void Node2D::updateTree(float deltaTime) {
        if (traversalActive()) {
            return;
        }
        const TraversalGuard guard(m_traversing);
        updateSubtree(deltaTime);
    }

    void Node2D::drawTree(SDL_Renderer* renderer, SDL_FPoint viewOffset) const {
        if (!renderer || traversalActive()) {
            return;
        }
        const TraversalGuard guard(m_traversing);
        Transform2D screenTransform;
        screenTransform.position = {-viewOffset.x, -viewOffset.y};
        drawSubtree(renderer, screenTransform);
    }

    void Node2D::updateSubtree(float deltaTime) {
        onUpdate(deltaTime);
        for (const auto& child : m_children) {
            child->updateSubtree(deltaTime);
        }
    }

    void Node2D::drawSubtree(SDL_Renderer* renderer, const Transform2D& parentTransform) const {
        if (!m_visible) {
            return;
        }
        const auto screenTransform = compose(parentTransform, m_transform);
        onDraw(renderer, screenTransform);
        for (const auto& child : m_children) {
            child->drawSubtree(renderer, screenTransform);
        }
    }
}
