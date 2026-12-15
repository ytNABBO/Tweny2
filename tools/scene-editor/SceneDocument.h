#pragma once

#include "assets/Scene2DAsset.h"

#include <cstddef>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>

namespace Tweny2SceneEditor {
    class SceneDocument {
    public:
        const Tweny2::Scene2DAsset& asset() const { return current().asset; }
        const std::filesystem::path& path() const { return m_path; }
        std::optional<std::size_t> selected() const { return current().selection; }
        void select(std::optional<std::size_t> index);

        bool dirty() const { return current().revision != m_savedRevision; }
        bool canUndo() const { return m_position > 0; }
        bool canRedo() const { return m_position + 1 < m_history.size(); }
        void newScene();
        bool open(const std::filesystem::path& path, std::string& error);
        bool save(const std::filesystem::path& path, Tweny2::AssetSaveMode mode, std::string& error);

        // Save a new scene with the selected branch's root at the origin.
        bool saveSelectedBranch(const std::filesystem::path& path, std::string& error) const;

        // Copy the authored subtree with its original local transforms.
        std::optional<Tweny2::Scene2DAsset> copySelectedBranch() const;

        // Append a copy under the selected parent or scene root and select its root.
        bool pasteBranch(const Tweny2::Scene2DAsset& branch, std::string& error);

        bool addNode(Tweny2::Scene2DNodeData node, std::string& error);
        bool editSelected(Tweny2::Scene2DNodeData node, std::string& error);

        // Copy the selected branch immediately after it among its siblings and select the copy.
        bool duplicateSelected(std::string& error);

        // Move one place within the current parent. Later siblings draw after earlier ones.
        bool canMoveSelectedSibling(bool later) const;
        bool moveSelectedSibling(bool later);

        // Move the branch to the end of the new parent's children, keeping its world transform.
        // An empty parent selects the scene root.
        bool reparentSelected(std::optional<std::size_t> parent, std::string& error);
        bool removeSelected();
        bool undo();
        bool redo();

    private:
        struct Revision {
            Tweny2::Scene2DAsset asset;
            std::optional<std::size_t> selection;
            std::size_t revision = 0;
        };

        Revision& current() { return m_history[m_position]; }
        const Revision& current() const { return m_history[m_position]; }

        bool insertBranch(Tweny2::Scene2DAsset branch, std::size_t insertion, std::string& error);
        void reset(Tweny2::Scene2DAsset next, std::filesystem::path path);
        void record(Tweny2::Scene2DAsset next, std::optional<std::size_t> selection);

        std::filesystem::path m_path;
        std::deque<Revision> m_history{Revision{}};
        std::size_t m_position = 0;
        std::size_t m_savedRevision = 0;
        std::size_t m_nextRevision = 1;
    };
}
