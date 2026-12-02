#pragma once

#include "graphics/TilemapData.h"

#include <cstddef>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Tweny2Editor {
    class MapDocument {
    public:
        bool open(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error);
        bool create(const std::filesystem::path& path, int columns, int rows, std::string& error,
                    int maxTileId = std::numeric_limits<int>::max());
        bool save(std::string& error);
        bool saveAs(const std::filesystem::path& path, std::string& error,
                    Tweny2::TilemapSaveMode mode = Tweny2::TilemapSaveMode::CreateNew);

        const Tweny2::TilemapData& map() const { return m_map; }
        const std::filesystem::path& path() const { return m_path; }
        bool dirty() const;

        // Group changes between these calls into one undo step. A standalone paint is one step.
        void beginStroke();
        bool paint(int col, int row, int id);
        void endStroke();

        bool canUndo() const;
        bool canRedo() const;
        bool undo();
        bool redo();

    private:
        struct TileChange {
            int before;
            int after;
        };

        using Stroke = std::map<std::pair<int, int>, TileChange>;

        void resetHistory(bool hasSavedFile);

        Tweny2::TilemapData m_map;
        std::filesystem::path m_path;
        int m_maxTileId = 0;
        bool m_newFile = false;
        bool m_strokeActive = false;
        Stroke m_stroke;
        std::vector<Stroke> m_history;
        std::size_t m_position = 0;
        std::optional<std::size_t> m_savedPosition = 0;
    };
}
