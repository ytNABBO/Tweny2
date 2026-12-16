#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace Tweny2 {
    struct Scene2DAsset;
}

namespace Tweny2SceneEditor {
    struct SceneRow {
        std::size_t node;
        int depth;
        bool hasChildren = false;
        bool collapsed = false;
        bool matchesSearch = false;
    };

    class SceneHierarchy {
    public:
        void reset();
        // Return whether the branch is collapsed after toggling.
        bool toggle(const Tweny2::Scene2DAsset& asset, std::size_t node);
        // Expand the selected node's ancestors and report whether any changed.
        bool reveal(const Tweny2::Scene2DAsset& asset, std::size_t node);
        // A nonempty query shows name matches and their ancestors without changing folds.
        std::vector<SceneRow> rows(const Tweny2::Scene2DAsset& asset, std::string_view query = {}) const;

    private:
        std::unordered_set<std::string> m_collapsedPaths;
    };
}
