#include "TilemapAsset.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace Tweny2 {
    namespace {
        constexpr std::string_view FORMAT = "TWENY2_TILEMAP";
        constexpr std::string_view VERSION = "1";
        constexpr std::size_t HEADER_LINES = 6;

        bool hasFilename(const std::filesystem::path& path) {
            const auto& text = path.native();
            return !path.filename().empty() && text.find(std::filesystem::path::value_type{}) == text.npos;
        }

        bool validReference(std::string_view path) {
            return !path.empty() && path.find('\0') == path.npos && path.find_first_of("\r\n") == path.npos;
        }

        bool positiveInt(std::string_view text, int& number) {
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
            return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && number > 0;
        }

        bool readField(std::istream& file, std::istringstream& value, std::string_view name, std::string& error) {
            std::string line;
            if (std::getline(file, line)) {
                value.clear();
                value.str(line);
                std::string field;
                if (value >> field && field == name) {
                    return true;
                }
            }
            error = "expected '" + std::string(name) + "' in the tilemap header";
            return false;
        }

        bool endOfField(std::istringstream& value) {
            value >> std::ws;
            return value.eof();
        }

        bool readSize(std::istream& file, std::istringstream& value, std::string_view name,
                      int& size, std::string& error) {
            if (!readField(file, value, name, error)) {
                return false;
            }
            std::string token;
            if (!(value >> token) || !positiveInt(token, size) || !endOfField(value)) {
                error = "expected a positive integer for '" + std::string(name) + "'";
                return false;
            }
            return true;
        }

        bool readHeader(std::istream& file, TilemapSettings& settings, std::string& reference, std::string& error) {
            std::istringstream value;
            value.imbue(std::locale::classic());
            if (!readField(file, value, FORMAT, error)) {
                return false;
            }
            std::string version;
            if (!(value >> version) || version != VERSION || !endOfField(value)) {
                error = "unsupported tilemap version, expected version " + std::string(VERSION);
                return false;
            }

            if (!readField(file, value, "tileset", error)) {
                return false;
            }
            value >> std::ws;
            if (value.peek() != '"' || !(value >> std::quoted(reference)) ||
                !validReference(reference) || !endOfField(value)) {
                error = "expected a quoted tileset path on one line";
                return false;
            }

            if (!readSize(file, value, "tile_size", settings.tileSize, error) ||
                !readSize(file, value, "tileset_columns", settings.tilesetColumns, error) ||
                !readField(file, value, "solid_ids", error)) {
                return false;
            }
            settings.solidTiles.clear();
            for (std::string token; value >> token;) {
                int id = 0;
                if (!positiveInt(token, id)) {
                    error = "expected only positive integer tile IDs in 'solid_ids'";
                    return false;
                }
                settings.solidTiles.push_back(id);
            }

            if (!readField(file, value, "grid", error)) {
                return false;
            }
            if (!endOfField(value)) {
                error = "expected the grid data to start on the next line";
                return false;
            }
            return true;
        }
    }

    bool isTilemapAssetPath(const std::filesystem::path& path) {
        auto extension = path.extension().u8string();
        for (char& character : extension) {
            if (character >= 'A' && character <= 'Z') {
                character = static_cast<char>(character - 'A' + 'a');
            }
        }
        return extension == ".tweny2map";
    }

    bool TilemapAsset::load(const std::filesystem::path& path, std::string& error) {
        if (!hasFilename(path)) {
            error = "expected a tilemap filename without null bytes";
            return false;
        }

        try {
            std::error_code fileError;
            const auto source = std::filesystem::canonical(path, fileError);
            if (fileError || !std::filesystem::is_regular_file(source, fileError)) {
                error = "could not open tilemap '" + path.u8string() + "'";
                if (fileError) {
                    error += ": " + fileError.message();
                }
                return false;
            }
            std::ifstream file(source, std::ios::binary);
            if (!file) {
                error = "could not open tilemap '" + path.u8string() + "'";
                return false;
            }

            TilemapAsset next;
            std::string reference;
            if (!readHeader(file, next.settings, reference, error)) {
                error += " in '" + path.u8string() + "'";
                return false;
            }

            const auto tileset = std::filesystem::u8path(reference);
            const auto candidate = source.parent_path() / tileset;
            next.settings.tilesetPath = std::filesystem::weakly_canonical(candidate, fileError);
            if (fileError || !next.settings.tilesetPath.is_absolute()) {
                error = "could not resolve tileset '" + reference + "' from '" + path.u8string() + "'";
                return false;
            }

            const int maxTileId = std::numeric_limits<int>::max();
            if (!next.data.readCsv(file, path, maxTileId, maxTileId / next.settings.tileSize, error, HEADER_LINES)) {
                return false;
            }
            *this = std::move(next);
            return true;
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }

    bool TilemapAsset::save(const std::filesystem::path& path, const TilemapData& data,
                           const TilemapSettings& settings, std::string& error, TilemapSaveMode mode) {
        if (!hasFilename(path)) {
            error = "expected a tilemap filename without null bytes";
            return false;
        }
        if (settings.tileSize <= 0 || settings.tilesetColumns <= 0) {
            error = "tile size and tileset column count must be positive";
            return false;
        }
        if (std::any_of(settings.solidTiles.begin(), settings.solidTiles.end(), [](int id) { return id <= 0; })) {
            error = "solid tile IDs must be positive";
            return false;
        }
        const int maxDimension = std::numeric_limits<int>::max() / settings.tileSize;
        if (data.columns() > maxDimension || data.rows() > maxDimension) {
            error = "map dimensions are too large for the tile size";
            return false;
        }

        try {
            if (!hasFilename(settings.tilesetPath) || !validReference(settings.tilesetPath.generic_u8string())) {
                error = "expected a tileset filename on one line without null bytes";
                return false;
            }

            const auto destination = std::filesystem::absolute(path);
            const auto directory = std::filesystem::weakly_canonical(destination.parent_path());
            const auto tileset = std::filesystem::weakly_canonical(std::filesystem::absolute(settings.tilesetPath));
            const auto relative = tileset.lexically_relative(directory);
            const auto reference = (relative.empty() ? tileset : relative).generic_u8string();
            if (!validReference(reference)) {
                error = "expected a tileset path on one line without null bytes";
                return false;
            }

            std::ostringstream header;
            header.imbue(std::locale::classic());
            header << FORMAT << ' ' << VERSION << '\n'
                   << "tileset " << std::quoted(reference) << '\n'
                   << "tile_size " << settings.tileSize << '\n'
                   << "tileset_columns " << settings.tilesetColumns << '\n'
                   << "solid_ids";
            for (int id : settings.solidTiles) {
                header << ' ' << id;
            }
            header << "\ngrid\n";
            return data.saveCsv(destination, error, mode, header.str());
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }
}
