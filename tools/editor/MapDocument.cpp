#include "MapDocument.h"

#include <system_error>

namespace Tweny2Editor {
    namespace {
        bool pathIsAvailable(const std::filesystem::path& path, std::string& error) {
            if (path.filename().empty() || path.native().find(std::filesystem::path::value_type{})
                != std::filesystem::path::string_type::npos) {
                error = "A new map needs a filename without null bytes.";
                return false;
            }

            std::error_code statusError;
            auto status = std::filesystem::symlink_status(path, statusError);
            if (statusError && statusError != std::errc::no_such_file_or_directory) {
                error = "Unable to check '" + path.u8string() + "': " + statusError.message();
                return false;
            }
            if (std::filesystem::exists(status)) {
                error = "A file already exists at '" + path.u8string() + "'.";
                return false;
            }
            return true;
        }
    }

    bool MapDocument::open(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error) {
        // Keep a linked map's destination so saving updates the map and preserves the link.
        std::error_code fileError;
        auto target = std::filesystem::canonical(path, fileError);
        if (fileError) {
            error = "Unable to open '" + path.u8string() + "': " + fileError.message();
            return false;
        }
        Tweny2::TilemapData map;
        if (!map.load(target, maxTileId, maxDimension, error)) {
            return false;
        }

        m_path = std::move(target);
        m_map = std::move(map);
        m_maxTileId = maxTileId;
        resetHistory(true);
        return true;
    }

    bool MapDocument::create(const std::filesystem::path& path, int columns, int rows, std::string& error,
                             int maxTileId) {
        if (maxTileId < 0) {
            error = "The maximum tile ID must be nonnegative.";
            return false;
        }
        if (!pathIsAvailable(path, error)) {
            return false;
        }

        Tweny2::TilemapData map;
        if (!map.create(columns, rows, error)) {
            return false;
        }

        m_path = path;
        m_map = std::move(map);
        m_maxTileId = maxTileId;
        resetHistory(false);
        return true;
    }

    bool MapDocument::save(std::string& error) {
        if (m_path.empty()) {
            error = "Open or create a map before saving.";
            return false;
        }

        endStroke();
        const auto mode = m_newFile ? Tweny2::TilemapSaveMode::CreateNew : Tweny2::TilemapSaveMode::Replace;
        if (!m_map.save(m_path, error, mode)) {
            return false;
        }

        m_newFile = false;
        m_savedPosition = m_position;
        return true;
    }

    bool MapDocument::dirty() const {
        return !m_savedPosition || *m_savedPosition != m_position || !m_stroke.empty();
    }

    void MapDocument::beginStroke() {
        m_strokeActive = true;
    }

    bool MapDocument::paint(int col, int row, int id) {
        if (col < 0 || col >= m_map.columns() || row < 0 || row >= m_map.rows() || id < 0 || id > m_maxTileId) {
            return false;
        }

        int previous = m_map.tileAt(col, row);
        if (previous == id) {
            return false;
        }

        auto change = m_stroke.try_emplace(std::make_pair(col, row), TileChange{previous, id}).first;
        m_map.setTile(col, row, id);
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
            // A new branch may discard the revision currently saved on disk.
            if (m_savedPosition && *m_savedPosition > m_position) {
                m_savedPosition.reset();
            }
            m_history.resize(m_position);
            m_history.push_back(std::move(m_stroke));
            m_stroke.clear();
            ++m_position;
        }
        m_strokeActive = false;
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

        --m_position;
        for (const auto& [cell, change] : m_history[m_position]) {
            m_map.setTile(cell.first, cell.second, change.before);
        }
        return true;
    }

    bool MapDocument::redo() {
        if (!canRedo()) {
            return false;
        }

        endStroke();
        for (const auto& [cell, change] : m_history[m_position]) {
            m_map.setTile(cell.first, cell.second, change.after);
        }
        ++m_position;
        return true;
    }

    void MapDocument::resetHistory(bool hasSavedFile) {
        m_stroke.clear();
        m_history.clear();
        m_position = 0;
        m_savedPosition = hasSavedFile ? std::optional<std::size_t>{0} : std::nullopt;
        m_strokeActive = false;
        m_newFile = !hasSavedFile;
    }
}
