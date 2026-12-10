#include "TilemapData.h"

#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <new>
#include <string_view>
#include <system_error>
#include <utility>

namespace {
    constexpr int temporaryFileAttempts = 100;

    std::string_view trim(std::string_view text) {
        constexpr std::string_view whitespace = " \t\r\n\f\v";
        const auto first = text.find_first_not_of(whitespace);
        if (first == std::string_view::npos) {
            return {};
        }

        const auto last = text.find_last_not_of(whitespace);
        return text.substr(first, last - first + 1);
    }

    bool parseTileId(std::string_view token, int& tileId) {
        token = trim(token);
        if (token.empty()) {
            return false;
        }
        if (token.size() > 1 && token.front() == '+' && token[1] != '-') {
            token.remove_prefix(1);
        }

        const char* end = token.data() + token.size();
        const auto parsed = std::from_chars(token.data(), end, tileId);
        return parsed.ec == std::errc{} && parsed.ptr == end && tileId >= 0;
    }

    bool validPath(const std::filesystem::path& path) {
        const auto& text = path.native();
        return !text.empty() && text.find(std::filesystem::path::value_type{}) == text.npos;
    }

    bool validateCsvLimits(int maxTileId, int maxDimension, std::string& error) {
        if (maxTileId < 0 || maxDimension <= 0) {
            error = "expected a non-negative tile ID limit and a positive dimension limit";
            return false;
        }
        return true;
    }

    std::string csvLocation(const std::filesystem::path& path, std::size_t lineNumber) {
        return "in '" + path.u8string() + "', line " + std::to_string(lineNumber);
    }

    std::FILE* createTemporaryFile(const std::filesystem::path& destination, std::filesystem::path& temporary) {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto suffix = ".tweny2-" + std::to_string(timestamp) + "-";
        for (int attempt = 0; attempt < temporaryFileAttempts; ++attempt) {
            temporary = destination.parent_path() / (suffix + std::to_string(attempt) + ".tmp");

            // Exclusive creation avoids truncating another save's temporary file.
#ifdef _WIN32
            std::FILE* file = _wfopen(temporary.c_str(), L"wbx");
#else
            std::FILE* file = std::fopen(temporary.c_str(), "wbx");
#endif
            if (file || errno != EEXIST) {
                return file;
            }
        }
        return nullptr;
    }

    bool writeText(std::FILE* file, std::string_view text) {
        return text.empty() || std::fwrite(text.data(), 1, text.size(), file) == text.size();
    }

    bool writeCsv(std::FILE* file, const Tweny2::TilemapData& map) {
        for (int row = 0; row < map.rows(); ++row) {
            for (int column = 0; column < map.columns(); ++column) {
                if (std::fprintf(file, column == 0 ? "%d" : ",%d", map.tileAt(column, row)) < 0) {
                    return false;
                }
            }
            if (std::fputc('\n', file) == EOF) {
                return false;
            }
        }
        return true;
    }
}

namespace Tweny2 {
    bool TilemapData::load(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error) {
        if (!validPath(path)) {
            error = "expected a non-empty map path without null bytes";
            return false;
        }
        if (!validateCsvLimits(maxTileId, maxDimension, error)) {
            return false;
        }

        std::ifstream file(path);
        if (!file.is_open()) {
            error = "cannot open '" + path.u8string() + "'";
            return false;
        }
        return readCsv(file, path, maxTileId, maxDimension, error);
    }

    bool TilemapData::readCsv(std::istream& stream, const std::filesystem::path& sourcePath,
                             int maxTileId, int maxDimension, std::string& error, std::size_t precedingLines,
                             int expectedColumns, int expectedRows) {
        if (!validateCsvLimits(maxTileId, maxDimension, error)) {
            return false;
        }

        const bool fixedShape = expectedColumns != 0 || expectedRows != 0;
        if (fixedShape && (expectedColumns <= 0 || expectedColumns > maxDimension ||
                           expectedRows <= 0 || expectedRows > maxDimension)) {
            error = "invalid grid dimensions in '" + sourcePath.u8string() + "'";
            return false;
        }

        std::vector<int> tiles;
        int columns = expectedColumns;
        int rows = 0;
        std::size_t lineNumber = precedingLines;
        std::string line;
        while ((!fixedShape || rows < expectedRows) && std::getline(stream, line)) {
            ++lineNumber;
            std::string_view cells = trim(line);
            if (cells.empty()) {
                if (fixedShape) {
                    error = csvLocation(sourcePath, lineNumber) + ": expected a grid row";
                    return false;
                }
                continue;
            }

            int count = 0;
            for (;;) {
                if (fixedShape && count == columns) {
                    error = csvLocation(sourcePath, lineNumber) + ": expected "
                        + std::to_string(columns) + " columns";
                    return false;
                }
                if (count == maxDimension || rows == maxDimension || tiles.size() == tiles.max_size()) {
                    error = "map dimensions are too large in '" + sourcePath.u8string() + "'";
                    return false;
                }

                const auto comma = cells.find(',');
                int tileId = 0;
                if (!parseTileId(cells.substr(0, comma), tileId)) {
                    error = csvLocation(sourcePath, lineNumber) + ", column " + std::to_string(count + 1)
                        + ": expected a non-negative integer tile ID in range";
                    return false;
                }
                if (tileId > maxTileId) {
                    error = csvLocation(sourcePath, lineNumber) + ", column " + std::to_string(count + 1)
                        + ": tile ID " + std::to_string(tileId) + " is outside the tileset";
                    return false;
                }

                tiles.push_back(tileId);
                ++count;
                if (comma == std::string_view::npos) {
                    break;
                }
                cells.remove_prefix(comma + 1);
            }

            if (rows == 0 && !fixedShape) {
                columns = count;
            } else if (count != columns) {
                error = csvLocation(sourcePath, lineNumber) + ": expected " + std::to_string(columns)
                    + " columns, got " + std::to_string(count);
                return false;
            }
            ++rows;
        }

        const bool complete = fixedShape && rows == expectedRows;
        if (stream.bad() || (!complete && !stream.eof())) {
            error = "could not read '" + sourcePath.u8string() + "'";
            return false;
        }
        if (fixedShape && !complete) {
            error = csvLocation(sourcePath, lineNumber + 1) + ": expected another grid row";
            return false;
        }
        if (rows == 0) {
            error = "no tile rows found in '" + sourcePath.u8string() + "'";
            return false;
        }

        m_tiles = std::move(tiles);
        m_rows = rows;
        m_columns = columns;
        error.clear();
        return true;
    }

    bool TilemapData::create(int columns, int rows, std::string& error) {
        if (columns <= 0 || rows <= 0) {
            error = "map dimensions must be positive";
            return false;
        }
        const auto width = static_cast<std::size_t>(columns);
        const auto height = static_cast<std::size_t>(rows);
        if (height > m_tiles.max_size() / width) {
            error = "map dimensions are too large";
            return false;
        }
        try {
            m_tiles = std::vector<int>(width * height, 0);
        } catch (const std::bad_alloc&) {
            error = "could not allocate the requested map";
            return false;
        }
        m_columns = columns;
        m_rows = rows;
        error.clear();
        return true;
    }

    bool TilemapData::save(const std::filesystem::path& path, std::string& error, TilemapSaveMode mode) const {
        return saveCsv(path, error, mode, {});
    }

    bool TilemapData::saveCsv(const std::filesystem::path& path, std::string& error,
                             TilemapSaveMode mode, std::string_view header,
                             const std::vector<CsvSection>& extraSections, std::string_view trailer) const {
        if (m_tiles.empty()) {
            error = "no map to save";
            return false;
        }
        if (!validPath(path) || path.filename().empty()) {
            error = "expected a map filename without null bytes";
            return false;
        }

        std::filesystem::path temporary;
        std::FILE* file = createTemporaryFile(path, temporary);
        if (!file) {
            error = "could not create a temporary file next to '" + path.u8string() + "'";
            return false;
        }
        std::error_code fileError;
#ifndef _WIN32
        if (mode == TilemapSaveMode::Replace) {
            const auto existing = std::filesystem::symlink_status(path, fileError);
            if (fileError == std::errc::no_such_file_or_directory) {
                fileError.clear();
            } else if (!fileError && std::filesystem::is_regular_file(existing)) {
                std::filesystem::permissions(temporary, existing.permissions() & std::filesystem::perms::all,
                                             fileError);
            }
        }
#endif
        bool wroteMap = !fileError && writeText(file, header) && writeCsv(file, *this);
        for (const auto& section : extraSections) {
            if (!wroteMap) {
                break;
            }
            wroteMap = writeText(file, section.header) && writeCsv(file, section.data);
        }
        wroteMap = wroteMap && writeText(file, trailer);
        const bool closed = std::fclose(file) == 0;
        const bool ready = wroteMap && closed;
        if (ready) {
            if (mode == TilemapSaveMode::CreateNew) {
                // Creating the link commits the complete file only if the destination is absent.
                std::filesystem::create_hard_link(temporary, path, fileError);
            } else {
                std::filesystem::rename(temporary, path, fileError);
            }
        }

        if (!ready || fileError || mode == TilemapSaveMode::CreateNew) {
            std::error_code cleanupError;
            std::filesystem::remove(temporary, cleanupError);
        }
        if (!ready) {
            error = fileError
                ? "could not preserve permissions for '" + path.u8string() + "': " + fileError.message()
                : "could not write map data for '" + path.u8string() + "'";
            return false;
        }
        if (fileError) {
            if (mode == TilemapSaveMode::CreateNew && fileError == std::errc::file_exists) {
                error = "the destination already exists at '" + path.u8string() + "'";
            } else if (mode == TilemapSaveMode::CreateNew) {
                error = "could not create a new map at '" + path.u8string()
                    + "' using a hard link: " + fileError.message();
            } else {
                error = "could not replace '" + path.u8string() + "': " + fileError.message();
            }
            return false;
        }

        error.clear();
        return true;
    }

    bool TilemapData::contains(int column, int row) const {
        return column >= 0 && column < columns() && row >= 0 && row < rows();
    }

    std::size_t TilemapData::index(int column, int row) const {
        return static_cast<std::size_t>(row) * m_columns + column;
    }

    int TilemapData::tileAt(int column, int row) const {
        return contains(column, row) ? m_tiles[index(column, row)] : 0;
    }

    bool TilemapData::setTile(int column, int row, int tileId) {
        if (tileId < 0 || !contains(column, row)) {
            return false;
        }
        m_tiles[index(column, row)] = tileId;
        return true;
    }
}
