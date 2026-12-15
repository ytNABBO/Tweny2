#include "SceneDocument.h"

#include <algorithm>
#include <cmath>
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
        using SceneNodes = std::vector<Tweny2::Scene2DNodeData>;
        using ChildOrder = std::vector<std::vector<std::size_t>>;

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

        bool sameAnimation(const std::optional<Tweny2::SpriteAnimationData>& first,
                           const std::optional<Tweny2::SpriteAnimationData>& second) {
            if (!first || !second) {
                return first.has_value() == second.has_value();
            }
            return first->frameCount == second->frameCount && first->secondsPerFrame == second->secondsPerFrame;
        }

        bool sameSprite(const std::optional<Tweny2::Scene2DSpriteData>& first,
                        const std::optional<Tweny2::Scene2DSpriteData>& second) {
            if (!first || !second) {
                return first.has_value() == second.has_value();
            }
            return first->texturePath == second->texturePath && samePoint(first->origin, second->origin) &&
                   sameRegion(first->region, second->region) && sameAnimation(first->animation, second->animation);
        }

        bool sameProperties(const Tweny2::Scene2DNodeData& first, const Tweny2::Scene2DNodeData& second) {
            const auto& before = first.transform;
            const auto& after = second.transform;
            return first.name == second.name && first.visible == second.visible && samePoint(before.position, after.position) &&
                   before.rotation == after.rotation && before.scale == after.scale &&
                   sameSprite(first.sprite, second.sprite) && first.tilemapPath == second.tilemapPath &&
                   first.scenePath == second.scenePath;
        }

        std::size_t childListIndex(int parent) {
            return parent == -1 ? 0 : static_cast<std::size_t>(parent) + 1;
        }

        ChildOrder groupChildren(const SceneNodes& nodes) {
            ChildOrder order(nodes.size() + 1);
            for (std::size_t index = 0; index < nodes.size(); ++index) {
                order[childListIndex(nodes[index].parent)].push_back(index);
            }
            return order;
        }

        Tweny2::Scene2DAsset copyBranch(const SceneNodes& nodes, std::size_t root) {
            Tweny2::Scene2DAsset branch;
            branch.nodes.push_back(nodes[root]);
            branch.nodes.back().parent = -1;

            // Parents precede their children, even when branches are interleaved.
            const auto outsideBranch = nodes.size();
            std::vector<std::size_t> remap(nodes.size(), outsideBranch);
            remap[root] = 0;
            for (auto index = root + 1; index < nodes.size(); ++index) {
                const auto& node = nodes[index];
                if (node.parent < 0 || remap[node.parent] == outsideBranch) {
                    continue;
                }
                remap[index] = branch.nodes.size();
                branch.nodes.push_back(node);
                branch.nodes.back().parent = static_cast<int>(remap[node.parent]);
            }
            return branch;
        }

        struct ReorderedScene {
            Tweny2::Scene2DAsset asset;
            std::size_t selection;
        };

        std::optional<ReorderedScene> reorderBranches(const SceneNodes& nodes, const ChildOrder& order,
                                                      std::size_t selected) {
            ReorderedScene next{{}, selected};
            next.asset.nodes.reserve(nodes.size());

            // Write parents before their descendants while preserving each parent's child order.
            const auto appendChildren = [&](auto&& append, std::size_t childGroup, int parent) -> bool {
                for (const auto index : order[childGroup]) {
                    const auto newIndex = next.asset.nodes.size();
                    if (index == selected) {
                        next.selection = newIndex;
                    }
                    next.asset.nodes.push_back(nodes[index]);
                    next.asset.nodes.back().parent = parent;
                    if (!order[index + 1].empty() &&
                        (newIndex > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
                         !append(append, index + 1, static_cast<int>(newIndex)))) {
                        return false;
                    }
                }
                return true;
            };
            if (!appendChildren(appendChildren, childListIndex(-1), -1)) {
                return std::nullopt;
            }
            return next;
        }

        Tweny2::Transform2D compose(const Tweny2::Transform2D& parent, const Tweny2::Transform2D& local) {
            return {parent.transformPoint(local.position), parent.rotation + local.rotation, parent.scale * local.scale};
        }

        Tweny2::Transform2D worldTransform(const SceneNodes& nodes, std::size_t index) {
            const auto& node = nodes[index];
            return node.parent == -1 ? node.transform :
                   compose(worldTransform(nodes, static_cast<std::size_t>(node.parent)), node.transform);
        }

        bool finite(const Tweny2::Transform2D& transform) {
            return std::isfinite(transform.position.x) && std::isfinite(transform.position.y) &&
                   std::isfinite(transform.rotation) && std::isfinite(transform.scale);
        }

        std::optional<Tweny2::Transform2D> relativeTransform(const Tweny2::Transform2D& world,
                                                          const Tweny2::Transform2D& parent) {
            const Tweny2::Transform2D rotationOnly{{}, parent.rotation};
            const auto axis = rotationOnly.transformPoint({1, 0});
            const double cosine = axis.x;
            const double sine = axis.y;
            const double divisor = parent.scale * (cosine * cosine + sine * sine);
            const double x = static_cast<double>(world.position.x) - parent.position.x;
            const double y = static_cast<double>(world.position.y) - parent.position.y;
            const double localX = (x * cosine + y * sine) / divisor;
            const double localY = (y * cosine - x * sine) / divisor;
            const double rotation = static_cast<double>(world.rotation) - parent.rotation;
            const double scale = static_cast<double>(world.scale) / parent.scale;
            const auto fitsFloat = [](double value) { return std::abs(value) <= std::numeric_limits<float>::max(); };
            if (!fitsFloat(localX) || !fitsFloat(localY) || !fitsFloat(rotation) || !fitsFloat(scale)) {
                return std::nullopt;
            }
            const Tweny2::Transform2D result{{static_cast<float>(localX), static_cast<float>(localY)},
                                             static_cast<float>(rotation), static_cast<float>(scale)};

            // A finite local transform can still lose the original position or angle through cancellation.
            const auto restored = compose(parent, result);
            constexpr double rounding = 8.0 * std::numeric_limits<float>::epsilon();
            const auto nearPosition = [&](float actual, float expected) {
                return std::abs(static_cast<double>(actual) - expected) <=
                       0.001 + std::abs(static_cast<double>(expected)) * rounding;
            };
            // Descendants inherit the unwrapped angle, so compare it before any modulo reduction.
            const double angleDifference = std::abs(static_cast<double>(restored.rotation) - world.rotation);
            if (!finite(restored) || !nearPosition(restored.position.x, world.position.x) ||
                !nearPosition(restored.position.y, world.position.y) || angleDifference > 0.001 ||
                std::abs(static_cast<double>(restored.scale) - world.scale) >
                    std::abs(static_cast<double>(world.scale)) * rounding) {
                return std::nullopt;
            }
            return result;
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

    bool SceneDocument::saveSelectedBranch(const fs::path& path, std::string& error) const {
        auto branch = copySelectedBranch();
        if (!branch) {
            error = "Select a node in the hierarchy to save its branch.";
            return false;
        }

        branch->nodes.front().transform = {};
        return branch->save(path, error, Tweny2::AssetSaveMode::CreateNew);
    }

    std::optional<Tweny2::Scene2DAsset> SceneDocument::copySelectedBranch() const {
        const auto index = selected();
        if (!index) {
            return std::nullopt;
        }
        return copyBranch(asset().nodes, *index);
    }

    bool SceneDocument::pasteBranch(const Tweny2::Scene2DAsset& branch, std::string& error) {
        if (branch.nodes.empty() || branch.nodes.front().parent != -1 ||
            std::any_of(std::next(branch.nodes.begin()), branch.nodes.end(), [](const auto& node) {
                return node.parent < 0;
            })) {
            error = "A pasted branch must contain exactly one root.";
            return false;
        }
        if (!branch.validate(error)) {
            return false;
        }

        const auto parent = selected();
        if (parent && *parent > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The selected parent is outside the scene format's index range.";
            return false;
        }

        auto pasted = branch;
        auto& root = pasted.nodes.front();
        root.parent = parent ? static_cast<int>(*parent) : -1;
        root.name = availableName(asset(), root.parent, root.name);
        return insertBranch(std::move(pasted), asset().nodes.size(), error);
    }

    bool SceneDocument::addNode(Tweny2::Scene2DNodeData node, std::string& error) {
        if (selected() && *selected() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The selected parent is outside the scene format's index range.";
            return false;
        }
        node.parent = selected() ? static_cast<int>(*selected()) : -1;
        const char* baseName = node.scenePath ? "Scene" : node.tilemapPath ? "Tilemap" : node.sprite ? "Sprite" : "Node";
        node.name = availableName(asset(), node.parent, baseName);

        const auto index = asset().nodes.size();
        auto next = asset();
        next.nodes.push_back(std::move(node));
        const bool valid = next.nodes.back().scenePath ? next.validateSceneLinks(m_path, error) : next.validate(error);
        if (!valid) {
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
        const bool linkChanged = next.nodes[*index].scenePath && next.nodes[*index].scenePath != previous.scenePath;
        const bool valid = linkChanged ? next.validateSceneLinks(m_path, error) : next.validate(error);
        if (!valid) {
            return false;
        }
        record(std::move(next), index);
        return true;
    }

    bool SceneDocument::duplicateSelected(std::string& error) {
        const auto index = selected();
        if (!index) {
            error = "Select a node to duplicate its branch.";
            return false;
        }

        const auto& source = asset().nodes[*index];
        auto branch = copyBranch(asset().nodes, *index);
        branch.nodes.front().parent = source.parent;
        branch.nodes.front().name = availableName(asset(), source.parent, source.name + " Copy");
        return insertBranch(std::move(branch), *index + 1, error);
    }

    bool SceneDocument::insertBranch(Tweny2::Scene2DAsset branch, std::size_t insertion, std::string& error) {
        const bool hasSceneLink = std::any_of(branch.nodes.begin(), branch.nodes.end(), [](const auto& node) {
            return node.scenePath.has_value();
        });

        auto next = asset();
        auto insertAt = std::next(next.nodes.begin(), static_cast<std::ptrdiff_t>(insertion));
        const auto shiftParent = [&](int& parent, std::size_t offset) {
            constexpr auto maxIndex = static_cast<std::size_t>(std::numeric_limits<int>::max());
            if (offset > maxIndex - static_cast<std::size_t>(parent)) {
                error = "The scene hierarchy is outside the scene format's index range.";
                return false;
            }
            parent += static_cast<int>(offset);
            return true;
        };
        // Keep existing records in order and adjust indices that follow the insertion.
        for (auto node = insertAt; node != next.nodes.end(); ++node) {
            if (node->parent >= 0 && static_cast<std::size_t>(node->parent) >= insertion &&
                !shiftParent(node->parent, branch.nodes.size())) {
                return false;
            }
        }
        for (auto child = std::next(branch.nodes.begin()); child != branch.nodes.end(); ++child) {
            if (!shiftParent(child->parent, insertion)) {
                return false;
            }
        }
        next.nodes.insert(insertAt, std::make_move_iterator(branch.nodes.begin()),
                          std::make_move_iterator(branch.nodes.end()));

        if (!(hasSceneLink ? next.validateSceneLinks(m_path, error) : next.validate(error))) {
            return false;
        }
        record(std::move(next), insertion);
        return true;
    }

    bool SceneDocument::canMoveSelectedSibling(bool later) const {
        const auto index = selected();
        if (!index) {
            return false;
        }
        const auto& nodes = asset().nodes;
        const auto node = std::next(nodes.begin(), static_cast<std::ptrdiff_t>(*index));
        const auto first = later ? std::next(node) : nodes.begin();
        const auto last = later ? nodes.end() : node;
        return std::any_of(first, last, [&](const auto& sibling) { return sibling.parent == node->parent; });
    }

    bool SceneDocument::moveSelectedSibling(bool later) {
        if (!canMoveSelectedSibling(later)) {
            return false;
        }
        const auto index = *selected();
        const auto& nodes = asset().nodes;
        auto order = groupChildren(nodes);
        auto& siblings = order[childListIndex(nodes[index].parent)];
        const auto position = std::find(siblings.begin(), siblings.end(), index);
        std::iter_swap(position, std::next(position, later ? 1 : -1));

        auto next = reorderBranches(nodes, order, index);
        if (!next) {
            return false;
        }
        record(std::move(next->asset), next->selection);
        return true;
    }

    bool SceneDocument::reparentSelected(std::optional<std::size_t> parent, std::string& error) {
        const auto index = selected();
        if (!index) {
            error = "Select a node to move to a new parent.";
            return false;
        }
        const auto& nodes = asset().nodes;
        if (parent && (*parent >= nodes.size() || *parent > static_cast<std::size_t>(std::numeric_limits<int>::max()))) {
            error = "The parent must be a node in this scene.";
            return false;
        }
        const int oldParent = nodes[*index].parent;
        const int newParent = parent ? static_cast<int>(*parent) : -1;
        if (newParent == oldParent) {
            error.clear();
            return true;
        }
        for (int ancestor = newParent; ancestor != -1; ancestor = nodes[ancestor].parent) {
            if (static_cast<std::size_t>(ancestor) == *index) {
                error = "Choose a parent outside the selected branch.";
                return false;
            }
        }

        const auto world = worldTransform(nodes, *index);
        const auto parentWorld = parent ? worldTransform(nodes, *parent) : Tweny2::Transform2D{};
        if (!finite(world) || !finite(parentWorld) || parentWorld.scale == 0.0f) {
            error = "Cannot preserve the node's world transform with this parent.";
            return false;
        }
        const auto local = relativeTransform(world, parentWorld);
        if (!local) {
            error = "Cannot preserve the node's world transform with this parent.";
            return false;
        }

        auto order = groupChildren(nodes);
        auto& oldSiblings = order[childListIndex(oldParent)];
        oldSiblings.erase(std::find(oldSiblings.begin(), oldSiblings.end(), *index));
        order[childListIndex(newParent)].push_back(*index);

        auto next = reorderBranches(nodes, order, *index);
        if (!next) {
            error = "The scene hierarchy is outside the scene format's index range.";
            return false;
        }
        next->asset.nodes[next->selection].transform = *local;
        if (!next->asset.validateSceneLinks(m_path, error)) {
            return false;
        }
        record(std::move(next->asset), next->selection);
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
