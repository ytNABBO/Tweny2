#pragma once

#include "Node2D.h"

namespace Tweny2 {
    class SceneInstance2D : public Node2D {
        class ContentRoot final : public Node2D {};

    public:
        SceneInstance2D() { addChild<ContentRoot>(); }

        // Linked nodes live under a dedicated root, alongside the instance's authored children.
        Node2D* content() { return const_cast<Node2D*>(std::as_const(*this).content()); }
        const Node2D* content() const {
            for (const auto& child : m_children) {
                if (const auto* root = dynamic_cast<const ContentRoot*>(child.get())) {
                    return root;
                }
            }
            return nullptr;
        }
    };
}
