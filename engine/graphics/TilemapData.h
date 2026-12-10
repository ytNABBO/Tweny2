#pragma once

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace Tweny2 {
    enum class TilemapSaveMode { Replace, CreateNew };

    class TilemapData {
        public:
            // Read a rectangular CSV map. Both limits are inclusive and a failed load preserves the current map.
            bool load(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error);
            bool create(int columns, int rows, std::string& error);

            // Save a complete CSV. CreateNew commits only when the destination path is available.
            bool save(const std::filesystem::path& path, std::string& error,
                      TilemapSaveMode mode = TilemapSaveMode::Replace) const;

            int columns() const { return m_tiles.empty() ? 0 : m_columns; }
            int rows() const { return m_tiles.empty() ? 0 : m_rows; }

            // Out-of-bounds queries return the empty tile ID 0.
            int tileAt(int column, int row) const;
            bool setTile(int column, int row, int tileId);

        private:
            friend struct TilemapAsset;

            struct CsvSection {
                std::string header;
                const TilemapData& data;
            };

            bool readCsv(std::istream& stream, const std::filesystem::path& sourcePath,
                         int maxTileId, int maxDimension, std::string& error, std::size_t precedingLines = 0,
                         int expectedColumns = 0, int expectedRows = 0);
            bool saveCsv(const std::filesystem::path& path, std::string& error,
                         TilemapSaveMode mode, std::string_view header,
                         const std::vector<CsvSection>& extraSections = {},
                         std::string_view trailer = {}) const;

            bool contains(int column, int row) const;
            std::size_t index(int column, int row) const;

            int m_columns = 0;
            int m_rows = 0;
            std::vector<int> m_tiles;
    };

    struct TilemapLayer {
        std::string name;
        TilemapData data;
        bool collidable = false;
    };

    struct TilemapMarker {
        std::string name;
        int column = 0;
        int row = 0;
    };
}
