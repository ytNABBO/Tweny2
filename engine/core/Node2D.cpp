#include "Node2D.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Tweny2 {
    namespace {
        Transform2D compose(const Transform2D& parent, const Transform2D& local) {
            return {parent.transformPoint(local.position), parent.rotation + local.rotation,
                    parent.scale * local.scale};
        }

        bool finitePoint(SDL_FPoint point) {
            return std::isfinite(point.x) && std::isfinite(point.y);
        }

        bool hasArea(const Transform2D& transform) {
            return finitePoint(transform.position) && std::isfinite(transform.rotation) &&
                   std::isfinite(transform.scale) && transform.scale != 0.0f;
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

    std::optional<SDL_FRect> Node2D::worldBounds() const {
        if (!ancestorsVisible()) {
            return std::nullopt;
        }

        const auto infinity = std::numeric_limits<float>::infinity();
        SDL_FPoint low{infinity, infinity};
        SDL_FPoint high{-infinity, -infinity};
        includeBounds(worldTransform(), low, high);
        const float width = high.x - low.x;
        const float height = high.y - low.y;
        if (width > 0.0f && height > 0.0f && std::isfinite(width) && std::isfinite(height)) {
            return SDL_FRect{low.x, low.y, width, height};
        }
        return std::nullopt;
    }

    const Node2D* Node2D::pick(SDL_FPoint worldPoint) const {
        return finitePoint(worldPoint) && ancestorsVisible() ? pickSubtree(worldTransform(), worldPoint) : nullptr;
    }

    bool Node2D::ancestorsVisible() const {
        for (auto* ancestor = m_parent; ancestor; ancestor = ancestor->m_parent) {
            if (!ancestor->m_visible) {
                return false;
            }
        }
        return true;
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

    void Node2D::drawTree(SDL_Renderer* renderer, SDL_FPoint viewOffset, float viewScale) const {
        if (!renderer || traversalActive()) {
            return;
        }
        const TraversalGuard guard(m_traversing);
        drawSubtree(renderer, m_transform, viewOffset, viewScale);
    }

    void Node2D::updateSubtree(float deltaTime) {
        onUpdate(deltaTime);
        for (const auto& child : m_children) {
            child->updateSubtree(deltaTime);
        }
    }

    void Node2D::drawSubtree(SDL_Renderer* renderer, const Transform2D& worldTransform,
                             SDL_FPoint viewOffset, float viewScale) const {
        if (!m_visible) {
            return;
        }
        const Transform2D screenTransform{{(worldTransform.position.x - viewOffset.x) * viewScale,
                                            (worldTransform.position.y - viewOffset.y) * viewScale},
                                           worldTransform.rotation, worldTransform.scale * viewScale};
        onDraw(renderer, screenTransform);
        for (const auto& child : m_children) {
            child->drawSubtree(renderer, compose(worldTransform, child->m_transform), viewOffset, viewScale);
        }
    }

    void Node2D::includeBounds(const Transform2D& worldTransform, SDL_FPoint& low, SDL_FPoint& high) const {
        if (!m_visible || !hasArea(worldTransform)) {
            return;
        }

        if (const auto bounds = localBounds(); bounds && bounds->w > 0.0f && bounds->h > 0.0f) {
            const float right = bounds->x + bounds->w;
            const float bottom = bounds->y + bounds->h;
            const std::array<SDL_FPoint, 4> corners{
                worldTransform.transformPoint({bounds->x, bounds->y}),
                worldTransform.transformPoint({right, bounds->y}),
                worldTransform.transformPoint({bounds->x, bottom}),
                worldTransform.transformPoint({right, bottom})
            };
            if (std::all_of(corners.begin(), corners.end(), finitePoint)) {
                for (const auto corner : corners) {
                    low.x = std::min(low.x, corner.x);
                    low.y = std::min(low.y, corner.y);
                    high.x = std::max(high.x, corner.x);
                    high.y = std::max(high.y, corner.y);
                }
            }
        }

        for (const auto& child : m_children) {
            child->includeBounds(compose(worldTransform, child->m_transform), low, high);
        }
    }

    const Node2D* Node2D::pickSubtree(const Transform2D& worldTransform, SDL_FPoint worldPoint) const {
        if (!m_visible || !hasArea(worldTransform)) {
            return nullptr;
        }
        // Children draw after their parent and later siblings draw on top.
        for (auto child = m_children.rbegin(); child != m_children.rend(); ++child) {
            if (const auto* hit = (*child)->pickSubtree(compose(worldTransform, (*child)->m_transform), worldPoint)) {
                return hit;
            }
        }

        const auto bounds = localBounds();
        if (!bounds) {
            return nullptr;
        }
        const SDL_FPoint offset{(worldPoint.x - worldTransform.position.x) / worldTransform.scale,
                                (worldPoint.y - worldTransform.position.y) / worldTransform.scale};
        const Transform2D inverseRotation{{}, -worldTransform.rotation};
        const auto point = inverseRotation.transformPoint(offset);
        if (point.x >= bounds->x && point.x - bounds->x < bounds->w &&
            point.y >= bounds->y && point.y - bounds->y < bounds->h && hitTestLocal(point)) {
            return this;
        }
        return nullptr;
    }
}
