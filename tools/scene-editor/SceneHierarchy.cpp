#include "SceneHierarchy.h"

#include "assets/Scene2DAsset.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace Tweny2SceneEditor {
    namespace {
        std::size_t parentIndex(const Tweny2::Scene2DAsset& asset, std::size_t node) {
            const auto parent = asset.nodes[node].parent;
            return parent >= 0 && static_cast<std::size_t>(parent) < node
                ? static_cast<std::size_t>(parent) : asset.nodes.size();
        }

        std::vector<std::string_view> branchNames(const Tweny2::Scene2DAsset& asset, std::size_t node) {
            std::vector<std::string_view> names;
            for (; node < asset.nodes.size(); node = parentIndex(asset, node)) {
                names.push_back(asset.nodes[node].name);
            }
            return names;
        }

        void appendName(std::string& path, std::string_view name) {
            path.append(name);
            // Scene names can contain path punctuation but cannot contain a null byte.
            path.push_back('\0');
        }

        char lowerAscii(char value) {
            return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
        }

        bool containsNameMatch(std::string_view name, std::string_view query) {
            return query.size() <= name.size() &&
                   std::search(name.begin(), name.end(), query.begin(), query.end(), [](char left, char right) {
                       return lowerAscii(left) == lowerAscii(right);
                   }) != name.end();
        }

        enum class SearchResult : unsigned char { Excluded, Ancestor, Match };
    }

    void SceneHierarchy::reset() {
        m_collapsedPaths.clear();
    }

    bool SceneHierarchy::toggle(const Tweny2::Scene2DAsset& asset, std::size_t node) {
        if (node >= asset.nodes.size()) {
            return false;
        }
        const auto firstPossibleChild = asset.nodes.begin() + static_cast<std::ptrdiff_t>(node + 1);
        if (std::none_of(firstPossibleChild, asset.nodes.end(), [node](const auto& candidate) {
                return candidate.parent >= 0 && static_cast<std::size_t>(candidate.parent) == node;
            })) {
            return false;
        }

        const auto names = branchNames(asset, node);
        std::string path;
        for (auto name = names.rbegin(); name != names.rend(); ++name) {
            appendName(path, *name);
        }
        if (m_collapsedPaths.erase(path) != 0) {
            return false;
        }
        m_collapsedPaths.insert(std::move(path));
        return true;
    }

    bool SceneHierarchy::reveal(const Tweny2::Scene2DAsset& asset, std::size_t node) {
        if (m_collapsedPaths.empty() || node >= asset.nodes.size()) {
            return false;
        }

        const auto names = branchNames(asset, parentIndex(asset, node));
        std::string path;
        bool changed = false;
        for (auto name = names.rbegin(); name != names.rend(); ++name) {
            appendName(path, *name);
            changed |= m_collapsedPaths.erase(path) != 0;
        }
        return changed;
    }

    std::vector<SceneRow> SceneHierarchy::rows(const Tweny2::Scene2DAsset& asset, std::string_view query) const {
        const auto count = asset.nodes.size();
        const bool filtering = !query.empty();
        std::vector<SearchResult> searchResults(filtering ? count : 0, SearchResult::Excluded);
        std::vector<std::size_t> firstChild(count + 1, count);
        std::vector<std::size_t> nextSibling(count, count);
        // Link siblings in insertion order without reordering the serialized node indices.
        for (std::size_t remaining = count; remaining > 0; --remaining) {
            const auto node = remaining - 1;
            const auto parent = parentIndex(asset, node);
            if (filtering) {
                if (containsNameMatch(asset.nodes[node].name, query)) {
                    searchResults[node] = SearchResult::Match;
                }
                if (searchResults[node] == SearchResult::Excluded) {
                    continue;
                }
                // Parents follow their descendants in this pass.
                if (parent != count) {
                    searchResults[parent] = SearchResult::Ancestor;
                }
            }
            nextSibling[node] = firstChild[parent];
            firstChild[parent] = node;
        }

        struct PendingRow {
            SceneRow row;
            std::size_t parentPathLength;
        };
        std::vector<SceneRow> rows;
        std::vector<PendingRow> pending;
        std::string path;
        const bool trackPaths = !filtering && !m_collapsedPaths.empty();
        if (!filtering && !trackPaths) {
            rows.reserve(count);
        }
        if (firstChild[count] != count) {
            pending.push_back({{firstChild[count], 0}, 0});
        }
        while (!pending.empty()) {
            auto [row, parentPathLength] = pending.back();
            pending.pop_back();
            const auto child = firstChild[row.node];
            row.hasChildren = child != count;
            row.matchesSearch = filtering && searchResults[row.node] == SearchResult::Match;
            if (row.hasChildren && trackPaths) {
                path.resize(parentPathLength);
                appendName(path, asset.nodes[row.node].name);
                row.collapsed = m_collapsedPaths.count(path) != 0;
            }
            rows.push_back(row);
            const auto sibling = nextSibling[row.node];
            if (sibling != count) {
                pending.push_back({{sibling, row.depth}, parentPathLength});
            }
            if (row.hasChildren && !row.collapsed) {
                pending.push_back({{child, row.depth + 1}, path.size()});
            }
        }
        return rows;
    }
}
