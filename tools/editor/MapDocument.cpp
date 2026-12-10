#include "MapDocument.h"

#include <algorithm>
#include <system_error>

namespace Tweny2Editor {
    namespace {
        std::filesystem::path openSource(const std::filesystem::path& path, std::string& error) {
            // Keep the linked map's destination so saving preserves the link itself.
            std::error_code fileError;
            auto target = std::filesystem::canonical(path, fileError);
            if (fileError) {
                error = "Unable to open '" + path.u8string() + "': " + fileError.message();
                return {};
            }
            return target;
        }

        std::filesystem::path saveDestination(const std::filesystem::path& path, Tweny2::TilemapSaveMode mode,
                                              std::string& error) {
            if (path.filename().empty() || path.native().find(std::filesystem::path::value_type{})
                != std::filesystem::path::string_type::npos) {
                error = "A map needs a filename without null bytes.";
                return {};
            }

            std::error_code fileError;
            const auto status = std::filesystem::symlink_status(path, fileError);
            if (fileError && fileError != std::errc::no_such_file_or_directory) {
                error = "Unable to check '" + path.u8string() + "': " + fileError.message();
                return {};
            }
            if (!std::filesystem::exists(status)) {
                return path;
            }
            if (mode == Tweny2::TilemapSaveMode::CreateNew) {
                error = "A file already exists at '" + path.u8string() + "'.";
                return {};
            }

            // Resolve a symlink so replacing its target preserves the link itself.
            auto target = std::filesystem::canonical(path, fileError);
            if (fileError) {
                error = "Unable to resolve '" + path.u8string() + "': " + fileError.message();
                return {};
            }
            const bool regularFile = std::filesystem::is_regular_file(target, fileError);
            if (fileError) {
                error = "Unable to check '" + target.u8string() + "': " + fileError.message();
                return {};
            }
            if (!regularFile) {
                error = "The destination '" + path.u8string() + "' must be a regular file.";
                return {};
            }
            return target;
        }

        void normalizeSolidTiles(std::vector<int>& solidTiles) {
            std::sort(solidTiles.begin(), solidTiles.end());
            solidTiles.erase(std::unique(solidTiles.begin(), solidTiles.end()), solidTiles.end());
        }

        bool sameSettings(const Tweny2::TilemapSettings& a, const Tweny2::TilemapSettings& b) {
            return a.tilesetPath == b.tilesetPath && a.tileSize == b.tileSize &&
                   a.tilesetColumns == b.tilesetColumns && a.solidTiles == b.solidTiles;
        }

        bool tilesFit(const Tweny2::TilemapData& grid, int maxTileId, std::string& error) {
            for (int row = 0; row < grid.rows(); ++row) {
                for (int column = 0; column < grid.columns(); ++column) {
                    const int id = grid.tileAt(column, row);
                    if (id > maxTileId) {
                        error = "Tile ID " + std::to_string(id) + " at column " + std::to_string(column) +
                                ", row " + std::to_string(row) + " exceeds the tileset's maximum ID of " +
                                std::to_string(maxTileId) + ".";
                        return false;
                    }
                }
            }
            return true;
        }

        bool sameDestination(const std::filesystem::path& a, const std::filesystem::path& b) {
            std::error_code error;
            if (a == b || std::filesystem::equivalent(a, b, error)) {
                return true;
            }
            const auto first = std::filesystem::weakly_canonical(a, error);
            if (error) {
                return false;
            }
            const auto second = std::filesystem::weakly_canonical(b, error);
            return !error && first == second;
        }
    }

    bool MapDocument::open(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error) {
        auto target = openSource(path, error);
        if (target.empty()) {
            return false;
        }
        Tweny2::TilemapData map;
        if (!map.load(target, maxTileId, maxDimension, error)) {
            return false;
        }

        Tweny2::TilemapSettings defaults;
        m_path = std::move(target);
        m_map = std::move(map);
        m_layers.clear();
        m_markers.clear();
        m_settings = std::move(defaults);
        m_savedSettings.reset();
        m_maxTileId = maxTileId;
        m_native = false;
        resetHistory(true);
        return true;
    }

    bool MapDocument::openNative(const std::filesystem::path& path, std::string& error) {
        auto target = openSource(path, error);
        if (target.empty()) {
            return false;
        }
        Tweny2::TilemapAsset asset;
        if (!asset.load(target, error)) {
            return false;
        }

        normalizeSolidTiles(asset.settings.solidTiles);
        auto savedSettings = asset.settings;
        m_path = std::move(target);
        m_map = std::move(asset.data);
        m_layers = std::move(asset.layers);
        m_markers = std::move(asset.markers);
        m_settings = std::move(asset.settings);
        m_savedSettings = std::move(savedSettings);
        m_maxTileId = std::numeric_limits<int>::max();
        m_native = true;
        resetHistory(true);
        return true;
    }

    bool MapDocument::create(const std::filesystem::path& path, int columns, int rows, std::string& error,
                             int maxTileId) {
        if (maxTileId < 0) {
            error = "The maximum tile ID must be nonnegative.";
            return false;
        }
        auto target = saveDestination(path, Tweny2::TilemapSaveMode::CreateNew, error);
        if (target.empty()) {
            return false;
        }

        Tweny2::TilemapData map;
        if (!map.create(columns, rows, error)) {
            return false;
        }

        Tweny2::TilemapSettings defaults;
        const bool native = Tweny2::isTilemapAssetPath(path);
        m_path = std::move(target);
        m_map = std::move(map);
        m_layers.clear();
        m_markers.clear();
        m_settings = std::move(defaults);
        m_savedSettings.reset();
        m_maxTileId = maxTileId;
        m_native = native;
        resetHistory(false);
        return true;
    }

    void MapDocument::setSettings(Tweny2::TilemapSettings settings) {
        normalizeSolidTiles(settings.solidTiles);
        m_settings = std::move(settings);
    }

    void MapDocument::setSolidTiles(std::vector<int> solidTiles) {
        normalizeSolidTiles(solidTiles);
        m_settings.solidTiles = std::move(solidTiles);
    }

    bool MapDocument::setTileLimit(int maxTileId, std::string& error) {
        if (maxTileId < 0) {
            error = "The maximum tile ID must be nonnegative.";
            return false;
        }
        if (!tilesFit(m_map, maxTileId, error)) {
            return false;
        }
        for (const auto& layer : m_layers) {
            if (!tilesFit(layer.data, maxTileId, error)) {
                error = "Layer '" + layer.name + "': " + error;
                return false;
            }
        }
        m_maxTileId = maxTileId;
        return true;
    }

    bool MapDocument::selectLayer(std::size_t layer) {
        if (layer > m_layers.size()) {
            return false;
        }
        if (layer != m_activeLayer) {
            endStroke();
            m_activeLayer = layer;
        }
        return true;
    }

    bool MapDocument::addLayer(std::string name, std::string& error) {
        if (name.empty() || name.find_first_of("\r\n") != std::string::npos || name.find('\0') != std::string::npos) {
            error = "A layer needs a nonempty name on one line.";
            return false;
        }
        if (m_layers.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The map has reached the maximum layer count.";
            return false;
        }
        Tweny2::TilemapLayer layer;
        layer.name = std::move(name);
        if (!layer.data.create(m_map.columns(), m_map.rows(), error)) {
            return false;
        }
        if (m_layers.size() == m_layers.capacity()) {
            m_layers.reserve(std::max(m_layers.size() + 1, m_layers.capacity() * 2));
        }
        performEdit(LayerPresenceEdit{m_layers.size() + 1, m_activeLayer, true, std::move(layer)});
        return true;
    }

    bool MapDocument::removeActiveLayer() {
        if (m_activeLayer == 0) {
            return false;
        }
        const auto nextSelection = std::min(m_activeLayer, m_layers.size() - 1);
        performEdit(LayerPresenceEdit{m_activeLayer, nextSelection, false, std::nullopt});
        return true;
    }

    bool MapDocument::moveActiveLayer(int step) {
        const auto destination = static_cast<long long>(m_activeLayer) + step;
        if (m_activeLayer == 0 || step == 0 || destination <= 0 ||
            static_cast<std::size_t>(destination) > m_layers.size()) {
            return false;
        }
        performEdit(LayerMoveEdit{m_activeLayer, static_cast<std::size_t>(destination)});
        return true;
    }

    bool MapDocument::toggleActiveLayerCollision() {
        if (m_activeLayer == 0) {
            return false;
        }
        performEdit(LayerCollisionEdit{m_activeLayer});
        return true;
    }

    bool MapDocument::selectMarker(std::size_t marker) {
        if (marker >= m_markers.size()) {
            return false;
        }
        m_activeMarker = marker;
        return true;
    }

    bool MapDocument::markerInBounds(int col, int row) const {
        return col >= 0 && col < m_map.columns() && row >= 0 && row < m_map.rows();
    }

    bool MapDocument::validMarkerName(const std::string& name, std::optional<std::size_t> except,
                                      std::string& error) const {
        if (name.empty() || name.find_first_of("\r\n") != std::string::npos || name.find('\0') != std::string::npos) {
            error = "A marker needs a nonempty name on one line.";
            return false;
        }
        for (std::size_t index = 0; index < m_markers.size(); ++index) {
            if (index != except && m_markers[index].name == name) {
                error = "A marker named '" + name + "' already exists.";
                return false;
            }
        }
        error.clear();
        return true;
    }

    bool MapDocument::addMarker(std::string name, int col, int row, std::string& error) {
        if (!markerInBounds(col, row)) {
            error = "Place the marker inside the map.";
            return false;
        }
        if (!validMarkerName(name, std::nullopt, error)) {
            return false;
        }
        if (m_markers.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The map has reached the maximum marker count.";
            return false;
        }
        if (m_markers.size() == m_markers.capacity()) {
            m_markers.reserve(std::max(m_markers.size() + 1, m_markers.capacity() * 2));
        }
        Tweny2::TilemapMarker marker{std::move(name), col, row};
        performEdit(MarkerPresenceEdit{m_markers.size(), m_activeMarker, true, std::move(marker)});
        return true;
    }

    bool MapDocument::moveActiveMarker(int col, int row) {
        if (!m_activeMarker || !markerInBounds(col, row)) {
            return false;
        }
        const auto& marker = m_markers[*m_activeMarker];
        if (marker.column == col && marker.row == row) {
            return false;
        }
        performEdit(MarkerMoveEdit{*m_activeMarker, col, row});
        return true;
    }

    bool MapDocument::renameActiveMarker(std::string name, std::string& error) {
        if (!m_activeMarker) {
            error = "Select a marker before renaming it.";
            return false;
        }
        if (!validMarkerName(name, m_activeMarker, error)) {
            return false;
        }
        if (m_markers[*m_activeMarker].name != name) {
            performEdit(MarkerNameEdit{*m_activeMarker, std::move(name)});
        }
        return true;
    }

    bool MapDocument::removeActiveMarker() {
        if (!m_activeMarker) {
            return false;
        }
        std::optional<std::size_t> nextSelection;
        if (m_markers.size() > 1) {
            nextSelection = std::min(*m_activeMarker, m_markers.size() - 2);
        }
        performEdit(MarkerPresenceEdit{*m_activeMarker, nextSelection, false, std::nullopt});
        return true;
    }

    bool MapDocument::save(std::string& error) {
        if (m_path.empty()) {
            error = "Open or create a map before saving.";
            return false;
        }
        if (!m_native && requiresNativeFormat()) {
            error = "Use Save As with a .tweny2map filename to save layers and markers.";
            return false;
        }

        endStroke();
        const auto mode = m_newFile ? Tweny2::TilemapSaveMode::CreateNew : Tweny2::TilemapSaveMode::Replace;
        return saveRevision(m_path, m_native, error, mode);
    }

    bool MapDocument::saveAs(const std::filesystem::path& path, std::string& error, Tweny2::TilemapSaveMode mode) {
        if (m_path.empty()) {
            error = "Open or create a map before saving.";
            return false;
        }

        auto target = saveDestination(path, mode, error);
        if (target.empty()) {
            return false;
        }
        const bool native = Tweny2::isTilemapAssetPath(path);
        if (!native && requiresNativeFormat()) {
            if (sameDestination(m_path, target)) {
                error = "Choose a separate CSV filename for the flattened export.";
                return false;
            }
            return exportCsv(target, error, mode);
        }

        // Prepare the history slot while the current stroke can still be left intact on failure.
        if (!m_stroke.empty()) {
            reserveHistorySlot();
        }
        if (!saveRevision(target, native, error, mode)) {
            return false;
        }

        m_path = std::move(target);
        return true;
    }

    bool MapDocument::saveRevision(const std::filesystem::path& path, bool native, std::string& error,
                                   Tweny2::TilemapSaveMode mode) {
        std::optional<Tweny2::TilemapSettings> savedSettings;
        if (native) {
            savedSettings.emplace(m_settings);
        }
        const bool saved = native ? Tweny2::TilemapAsset::save(path, m_map, m_settings, m_layers, m_markers, error, mode) :
                                    m_map.save(path, error, mode);
        if (!saved) {
            return false;
        }

        endStroke();
        m_native = native;
        m_newFile = false;
        m_savedPosition = m_position;
        m_savedSettings = std::move(savedSettings);
        return true;
    }

    bool MapDocument::exportCsv(const std::filesystem::path& path, std::string& error,
                                Tweny2::TilemapSaveMode mode) const {
        if (m_layers.empty()) {
            return m_map.save(path, error, mode);
        }
        Tweny2::TilemapData flattened;
        if (!flattened.create(m_map.columns(), m_map.rows(), error)) {
            return false;
        }
        for (int row = 0; row < m_map.rows(); ++row) {
            for (int column = 0; column < m_map.columns(); ++column) {
                int id = 0;
                for (auto layer = m_layers.rbegin(); layer != m_layers.rend() && id == 0; ++layer) {
                    id = layer->data.tileAt(column, row);
                }
                flattened.setTile(column, row, id == 0 ? m_map.tileAt(column, row) : id);
            }
        }
        return flattened.save(path, error, mode);
    }

    bool MapDocument::dirty() const {
        return !m_savedPosition || *m_savedPosition != m_position || !m_stroke.empty() ||
               (m_native && (!m_savedSettings || !sameSettings(m_settings, *m_savedSettings)));
    }

    void MapDocument::beginStroke() {
        m_strokeActive = true;
    }

    bool MapDocument::paint(int col, int row, int id) {
        auto& grid = gridAt(m_activeLayer);
        if (col < 0 || col >= grid.columns() || row < 0 || row >= grid.rows() || id < 0 || id > m_maxTileId) {
            return false;
        }

        const int previous = grid.tileAt(col, row);
        if (previous == id) {
            return false;
        }

        auto change = m_stroke.try_emplace(std::make_pair(col, row), TileChange{previous, id}).first;
        grid.setTile(col, row, id);
        if (change->second.before == id) {
            m_stroke.erase(change);
        } else {
            change->second.after = id;
        }
        if (!m_strokeActive) {
            endStroke();
        }
        return true;
    }

    void MapDocument::endStroke() {
        if (!m_stroke.empty()) {
            reserveHistorySlot();
            recordEdit(BrushEdit{m_activeLayer, std::move(m_stroke)});
            m_stroke.clear();
        }
        m_strokeActive = false;
    }

    void MapDocument::reserveHistorySlot() {
        if (m_position == m_history.capacity()) {
            m_history.reserve(std::max(m_position + 1, m_history.capacity() * 2));
        }
    }

    MapDocument::Edit& MapDocument::recordEdit(Edit edit) {
        // A new branch may discard the revision currently saved on disk.
        if (m_savedPosition && *m_savedPosition > m_position) {
            m_savedPosition.reset();
        }
        m_history.erase(m_history.begin() + static_cast<std::ptrdiff_t>(m_position), m_history.end());
        m_history.push_back(std::move(edit));
        ++m_position;
        return m_history.back();
    }

    void MapDocument::performEdit(Edit edit) {
        endStroke();
        reserveHistorySlot();
        apply(recordEdit(std::move(edit)), true);
    }

    void MapDocument::apply(Edit& edit, bool forward) {
        std::visit([this, forward](auto& change) { apply(change, forward); }, edit);
    }

    Tweny2::TilemapData& MapDocument::gridAt(std::size_t layer) {
        return layer == 0 ? m_map : m_layers[layer - 1].data;
    }

    void MapDocument::apply(BrushEdit& edit, bool forward) {
        auto& grid = gridAt(edit.layer);
        for (const auto& [cell, change] : edit.changes) {
            grid.setTile(cell.first, cell.second, forward ? change.after : change.before);
        }
        m_activeLayer = edit.layer;
    }

    void MapDocument::apply(LayerPresenceEdit& edit, bool forward) {
        auto slot = m_layers.begin() + static_cast<std::ptrdiff_t>(edit.layer - 1);
        if (forward == edit.added) {
            m_layers.insert(slot, std::move(*edit.detached));
            edit.detached.reset();
            m_activeLayer = edit.layer;
        } else {
            edit.detached.emplace(std::move(*slot));
            m_layers.erase(slot);
            m_activeLayer = edit.selectionWithoutLayer;
        }
    }

    void MapDocument::apply(LayerMoveEdit& edit, bool forward) {
        const auto from = forward ? edit.from : edit.to;
        const auto to = forward ? edit.to : edit.from;
        const auto source = m_layers.begin() + static_cast<std::ptrdiff_t>(from - 1);
        const auto destination = m_layers.begin() + static_cast<std::ptrdiff_t>(to - 1);
        if (from < to) {
            std::rotate(source, source + 1, destination + 1);
        } else {
            std::rotate(destination, source, source + 1);
        }
        m_activeLayer = to;
    }

    void MapDocument::apply(LayerCollisionEdit& edit, bool) {
        auto& layer = m_layers[edit.layer - 1];
        layer.collidable = !layer.collidable;
        m_activeLayer = edit.layer;
    }

    void MapDocument::apply(MarkerPresenceEdit& edit, bool forward) {
        auto slot = m_markers.begin() + static_cast<std::ptrdiff_t>(edit.marker);
        if (forward == edit.added) {
            m_markers.insert(slot, std::move(*edit.detached));
            edit.detached.reset();
            m_activeMarker = edit.marker;
        } else {
            edit.detached.emplace(std::move(*slot));
            m_markers.erase(slot);
            m_activeMarker = edit.selectionWithoutMarker;
        }
    }

    void MapDocument::apply(MarkerMoveEdit& edit, bool) {
        auto& marker = m_markers[edit.marker];
        std::swap(marker.column, edit.column);
        std::swap(marker.row, edit.row);
        m_activeMarker = edit.marker;
    }

    void MapDocument::apply(MarkerNameEdit& edit, bool) {
        m_markers[edit.marker].name.swap(edit.name);
        m_activeMarker = edit.marker;
    }

    bool MapDocument::canUndo() const {
        return m_position > 0 || !m_stroke.empty();
    }

    bool MapDocument::canRedo() const {
        return m_position < m_history.size() && m_stroke.empty();
    }

    bool MapDocument::undo() {
        endStroke();
        if (!canUndo()) {
            return false;
        }

        apply(m_history[m_position - 1], false);
        --m_position;
        return true;
    }

    bool MapDocument::redo() {
        if (!canRedo()) {
            return false;
        }

        endStroke();
        apply(m_history[m_position], true);
        ++m_position;
        return true;
    }

    void MapDocument::resetHistory(bool hasSavedFile) {
        m_activeLayer = 0;
        m_activeMarker.reset();
        m_stroke.clear();
        m_history.clear();
        m_position = 0;
        m_savedPosition = hasSavedFile ? std::optional<std::size_t>{0} : std::nullopt;
        m_strokeActive = false;
        m_newFile = !hasSavedFile;
    }
}
