#include "SceneDocument.h"

#include <iterator>
#include <limits>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Tweny2SceneEditor {
    namespace {
        namespace fs = std::filesystem;

        bool validPath(const fs::path& path) {
            const auto& text = path.native();
            return !path.filename().empty() && text.find(fs::path::value_type{}) == text.npos;
        }

        std::string availableName(const Tweny2::Scene2DAsset& asset, int parent, const std::string& base) {
            std::unordered_set<std::string_view> names;
            for (const auto& node : asset.nodes) {
                if (node.parent == parent) {
                    names.insert(node.name);
                }
            }
            std::string name = base;
            for (std::size_t number = 2; names.count(name); ++number) {
                name = base + " " + std::to_string(number);
            }
            return name;
        }

        bool samePoint(SDL_FPoint first, SDL_FPoint second) {
            return first.x == second.x && first.y == second.y;
        }

        bool sameRegion(const std::optional<SDL_Rect>& first, const std::optional<SDL_Rect>& second) {
            if (!first || !second) {
                return first.has_value() == second.has_value();
            }
            return SDL_RectEquals(&*first, &*second);
        }

        bool sameSprite(const std::optional<Tweny2::Scene2DSpriteData>& first,
                        const std::optional<Tweny2::Scene2DSpriteData>& second) {
            if (!first || !second) {
                return first.has_value() == second.has_value();
            }
            return first->texturePath == second->texturePath && samePoint(first->origin, second->origin) &&
                   sameRegion(first->region, second->region);
        }

        bool sameProperties(const Tweny2::Scene2DNodeData& first, const Tweny2::Scene2DNodeData& second) {
            const auto& before = first.transform;
            const auto& after = second.transform;
            return first.name == second.name && first.visible == second.visible && samePoint(before.position, after.position) &&
                   before.rotation == after.rotation && before.scale == after.scale &&
                   sameSprite(first.sprite, second.sprite) && first.tilemapPath == second.tilemapPath;
        }
    }

    void SceneDocument::select(std::optional<std::size_t> index) {
        if (!index || *index < asset().nodes.size()) {
            current().selection = index;
        }
    }

    void SceneDocument::newScene() {
        reset({}, {});
    }

    bool SceneDocument::open(const fs::path& path, std::string& error) {
        if (!validPath(path)) {
            error = "A scene needs a filename without null bytes.";
            return false;
        }
        std::error_code fileError;
        auto source = fs::canonical(path, fileError);
        if (fileError) {
            error = "Unable to open '" + path.u8string() + "': " + fileError.message();
            return false;
        }
        Tweny2::Scene2DAsset loaded;
        if (!loaded.load(source, error)) {
            return false;
        }
        reset(std::move(loaded), std::move(source));
        return true;
    }

    bool SceneDocument::save(const fs::path& path, Tweny2::AssetSaveMode mode, std::string& error) {
        if (!validPath(path)) {
            error = "A scene needs a filename without null bytes.";
            return false;
        }
        std::error_code fileError;
        auto destination = fs::absolute(path, fileError);
        if (!fileError && mode == Tweny2::AssetSaveMode::Replace) {
            const auto status = fs::symlink_status(destination, fileError);
            if (fileError == std::errc::no_such_file_or_directory) {
                fileError.clear();
            } else if (!fileError && fs::exists(status)) {
                auto resolved = fs::canonical(destination, fileError);
                const bool regularFile = !fileError && fs::is_regular_file(resolved, fileError);
                if (!fileError && !regularFile) {
                    error = "The scene destination '" + path.u8string() + "' must be a regular file.";
                    return false;
                }
                destination = std::move(resolved);
            }
        }
        if (fileError) {
            error = "Unable to resolve '" + path.u8string() + "': " + fileError.message();
            return false;
        }
        if (!asset().save(destination, error, mode)) {
            return false;
        }
        m_path = std::move(destination);
        m_savedRevision = current().revision;
        return true;
    }

    bool SceneDocument::addNode(Tweny2::Scene2DNodeData node, std::string& error) {
        if (selected() && *selected() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The selected parent is outside the scene format's index range.";
            return false;
        }
        node.parent = selected() ? static_cast<int>(*selected()) : -1;
        const char* baseName = node.tilemapPath ? "Tilemap" : node.sprite ? "Sprite" : "Node";
        node.name = availableName(asset(), node.parent, baseName);

        const auto index = asset().nodes.size();
        auto next = asset();
        next.nodes.push_back(std::move(node));
        if (!next.validate(error)) {
            return false;
        }
        record(std::move(next), index);
        return true;
    }

    bool SceneDocument::editSelected(Tweny2::Scene2DNodeData node, std::string& error) {
        const auto index = selected();
        if (!index) {
            error = "Select a node to edit its properties.";
            return false;
        }
        const auto& previous = asset().nodes[*index];
        if (sameProperties(previous, node)) {
            error.clear();
            return true;
        }
        node.parent = previous.parent;
        auto next = asset();
        next.nodes[*index] = std::move(node);
        if (!next.validate(error)) {
            return false;
        }
        record(std::move(next), index);
        return true;
    }

    bool SceneDocument::removeSelected() {
        const auto index = selected();
        if (!index) {
            return false;
        }
        const auto& nodes = asset().nodes;
        const auto removed = nodes.size();
        std::vector<std::size_t> remap(nodes.size(), removed);
        Tweny2::Scene2DAsset next;
        next.nodes.reserve(nodes.size() - 1);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const auto& node = nodes[i];
            if (i == *index || (node.parent >= 0 && remap[node.parent] == removed)) {
                continue;
            }
            remap[i] = next.nodes.size();
            next.nodes.push_back(node);
            if (node.parent >= 0) {
                next.nodes.back().parent = static_cast<int>(remap[node.parent]);
            }
        }
        std::optional<std::size_t> parent;
        if (nodes[*index].parent >= 0) {
            parent = remap[nodes[*index].parent];
        }
        record(std::move(next), parent);
        return true;
    }

    bool SceneDocument::undo() {
        if (!canUndo()) {
            return false;
        }
        --m_position;
        return true;
    }

    bool SceneDocument::redo() {
        if (!canRedo()) {
            return false;
        }
        ++m_position;
        return true;
    }

    void SceneDocument::reset(Tweny2::Scene2DAsset next, fs::path path) {
        std::deque<Revision> history;
        history.push_back({std::move(next), std::nullopt, 0});
        m_history.swap(history);
        m_path = std::move(path);
        m_position = 0;
        m_savedRevision = 0;
        m_nextRevision = 1;
    }

    void SceneDocument::record(Tweny2::Scene2DAsset next, std::optional<std::size_t> selection) {
        constexpr std::size_t MAX_REVISIONS = 65;

        m_history.push_back({std::move(next), selection, m_nextRevision});
        ++m_nextRevision;
        const auto firstRedo = std::next(m_history.begin(), static_cast<std::ptrdiff_t>(m_position + 1));
        m_history.erase(firstRedo, std::prev(m_history.end()));
        if (m_history.size() > MAX_REVISIONS) {
            m_history.pop_front();
        }
        m_position = m_history.size() - 1;
    }
}
