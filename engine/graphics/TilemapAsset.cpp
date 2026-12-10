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
#include <unordered_set>
#include <utility>

namespace Tweny2 {
    namespace {
        constexpr std::string_view FORMAT = "TWENY2_TILEMAP";
        constexpr std::string_view SINGLE_GRID_VERSION = "1";
        constexpr std::string_view LAYERED_VERSION = "2";
        constexpr std::string_view MARKERS_VERSION = "3";

        struct MapHeader {
            bool layered = false;
            bool hasMarkerSection = false;
            int columns = 0;
            int rows = 0;
            int layerCount = 0;
        };

        bool hasFilename(const std::filesystem::path& path) {
            const auto& text = path.native();
            return !path.filename().empty() && text.find(std::filesystem::path::value_type{}) == text.npos;
        }

        bool validSingleLineText(std::string_view text) {
            return !text.empty() && text.find('\0') == text.npos && text.find_first_of("\r\n") == text.npos;
        }

        bool parseInt(std::string_view text, int& number) {
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
            return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
        }

        bool positiveInt(std::string_view text, int& number) {
            return parseInt(text, number) && number > 0;
        }

        bool readField(std::istream& file, std::istringstream& value, std::string_view name,
                       std::size_t& lineNumber, std::string& error) {
            ++lineNumber;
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

        bool readCount(std::istringstream& value, int& count) {
            std::string token;
            return (value >> token) && parseInt(token, count) && count >= 0 && endOfField(value);
        }

        bool readSize(std::istream& file, std::istringstream& value, std::string_view name,
                      int& size, std::size_t& lineNumber, std::string& error) {
            if (!readField(file, value, name, lineNumber, error)) {
                return false;
            }
            std::string token;
            if (!(value >> token) || !positiveInt(token, size) || !endOfField(value)) {
                error = "expected a positive integer for '" + std::string(name) + "'";
                return false;
            }
            return true;
        }

        bool readLayeredHeader(std::istream& file, std::istringstream& value, MapHeader& header,
                               int tileSize, std::size_t& lineNumber, std::string& error) {
            std::string columns;
            std::string rows;
            if (!readField(file, value, "size", lineNumber, error) || !(value >> columns >> rows) ||
                !positiveInt(columns, header.columns) || !positiveInt(rows, header.rows) || !endOfField(value)) {
                error = "expected positive column and row counts in 'size'";
                return false;
            }
            const int maxDimension = std::numeric_limits<int>::max() / tileSize;
            if (header.columns > maxDimension || header.rows > maxDimension) {
                error = "map dimensions are too large for the tile size";
                return false;
            }

            if (!readField(file, value, "layers", lineNumber, error) || !readCount(value, header.layerCount)) {
                error = "expected a non-negative overlay count in 'layers'";
                return false;
            }
            return true;
        }

        bool readHeader(std::istream& file, TilemapSettings& settings, std::string& reference,
                        MapHeader& header, std::size_t& lineNumber, std::string& error) {
            std::istringstream value;
            value.imbue(std::locale::classic());
            if (!readField(file, value, FORMAT, lineNumber, error)) {
                return false;
            }
            std::string version;
            if (!(value >> version) ||
                (version != SINGLE_GRID_VERSION && version != LAYERED_VERSION && version != MARKERS_VERSION) ||
                !endOfField(value)) {
                error = "unsupported tilemap version, expected version 1, 2, or 3";
                return false;
            }
            header.layered = version != SINGLE_GRID_VERSION;
            header.hasMarkerSection = version == MARKERS_VERSION;

            if (!readField(file, value, "tileset", lineNumber, error)) {
                return false;
            }
            value >> std::ws;
            if (value.peek() != '"' || !(value >> std::quoted(reference)) ||
                !validSingleLineText(reference) || !endOfField(value)) {
                error = "expected a quoted tileset path on one line";
                return false;
            }

            if (!readSize(file, value, "tile_size", settings.tileSize, lineNumber, error) ||
                !readSize(file, value, "tileset_columns", settings.tilesetColumns, lineNumber, error) ||
                !readField(file, value, "solid_ids", lineNumber, error)) {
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

            if (header.layered && !readLayeredHeader(file, value, header, settings.tileSize, lineNumber, error)) {
                return false;
            }

            if (!readField(file, value, "grid", lineNumber, error)) {
                return false;
            }
            if (!endOfField(value)) {
                error = "expected the grid data to start on the next line";
                return false;
            }
            return true;
        }

        bool readLayer(std::istream& file, std::istringstream& value, TilemapLayer& layer,
                       std::size_t& lineNumber, std::string& error) {
            if (!readField(file, value, "layer", lineNumber, error)) {
                error = "expected an overlay layer declaration";
                return false;
            }
            value >> std::ws;
            if (value.peek() != '"' || !(value >> std::quoted(layer.name)) || !validSingleLineText(layer.name) ||
                (value.peek() != ' ' && value.peek() != '\t')) {
                error = "expected a quoted non-empty layer name followed by a collision flag";
                return false;
            }
            std::string collision;
            if (!(value >> collision) || (collision != "0" && collision != "1") || !endOfField(value)) {
                error = "expected a layer collision flag of 0 or 1";
                return false;
            }
            layer.collidable = collision == "1";
            return true;
        }

        bool validateMarker(const TilemapMarker& marker, int columns, int rows,
                            std::unordered_set<std::string>& names, std::string& error) {
            if (!validSingleLineText(marker.name)) {
                error = "expected a non-empty marker name on one line without null bytes";
                return false;
            }
            if (marker.column < 0 || marker.column >= columns || marker.row < 0 || marker.row >= rows) {
                error = "marker '" + marker.name + "' is outside the tilemap";
                return false;
            }
            if (!names.insert(marker.name).second) {
                error = "duplicate marker name '" + marker.name + "'";
                return false;
            }
            return true;
        }

        bool readMarker(std::istream& file, std::istringstream& value, TilemapMarker& marker,
                        std::size_t& lineNumber, std::string& error) {
            if (!readField(file, value, "marker", lineNumber, error)) {
                error = "expected a marker declaration";
                return false;
            }
            value >> std::ws;
            if (value.peek() != '"' || !(value >> std::quoted(marker.name)) ||
                (value.peek() != ' ' && value.peek() != '\t')) {
                error = "expected a quoted marker name followed by coordinates";
                return false;
            }
            std::string column;
            std::string row;
            if (!(value >> column >> row) || !parseInt(column, marker.column) ||
                !parseInt(row, marker.row) || !endOfField(value)) {
                error = "expected integer column and row coordinates for the marker";
                return false;
            }
            return true;
        }

        bool readMarkers(std::istream& file, std::istringstream& value, const MapHeader& header,
                         std::vector<TilemapMarker>& markers, std::size_t& lineNumber, std::string& error) {
            int count = 0;
            if (!readField(file, value, "markers", lineNumber, error) || !readCount(value, count)) {
                error = "expected a non-negative marker count in 'markers'";
                return false;
            }

            std::unordered_set<std::string> names;
            for (int index = 0; index < count; ++index) {
                TilemapMarker marker;
                if (!readMarker(file, value, marker, lineNumber, error) ||
                    !validateMarker(marker, header.columns, header.rows, names, error)) {
                    return false;
                }
                markers.push_back(std::move(marker));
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
            MapHeader header;
            std::size_t line = 0;
            if (!readHeader(file, next.settings, reference, header, line, error)) {
                if (header.layered) {
                    error += " at line " + std::to_string(line);
                }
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
            const int maxDimension = maxTileId / next.settings.tileSize;
            if (!next.data.readCsv(file, path, maxTileId, maxDimension, error, line,
                                   header.columns, header.rows)) {
                return false;
            }

            if (header.layered) {
                line += static_cast<std::size_t>(header.rows);
                std::istringstream value;
                value.imbue(std::locale::classic());
                for (int index = 0; index < header.layerCount; ++index) {
                    TilemapLayer layer;
                    if (!readLayer(file, value, layer, line, error)) {
                        error += " at line " + std::to_string(line) + " in '" + path.u8string() + "'";
                        return false;
                    }
                    if (!layer.data.readCsv(file, path, maxTileId, maxDimension, error, line,
                                            header.columns, header.rows)) {
                        return false;
                    }
                    line += static_cast<std::size_t>(header.rows);
                    next.layers.push_back(std::move(layer));
                }
                if (header.hasMarkerSection && !readMarkers(file, value, header, next.markers, line, error)) {
                    error += " at line " + std::to_string(line) + " in '" + path.u8string() + "'";
                    return false;
                }
                if (file.peek() != std::char_traits<char>::eof()) {
                    error = "unexpected input at line " + std::to_string(line + 1) + " in '" + path.u8string() + "'";
                    return false;
                }
                if (file.bad() || !file.eof()) {
                    error = "could not read '" + path.u8string() + "'";
                    return false;
                }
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
        return save(path, data, settings, {}, error, mode);
    }

    bool TilemapAsset::save(const std::filesystem::path& path, const TilemapData& data,
                           const TilemapSettings& settings, const std::vector<TilemapLayer>& layers,
                           std::string& error, TilemapSaveMode mode) {
        return save(path, data, settings, layers, {}, error, mode);
    }

    bool TilemapAsset::save(const std::filesystem::path& path, const TilemapData& data,
                           const TilemapSettings& settings, const std::vector<TilemapLayer>& layers,
                           const std::vector<TilemapMarker>& markers, std::string& error, TilemapSaveMode mode) {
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
        if (layers.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "too many overlay layers";
            return false;
        }
        for (const auto& layer : layers) {
            if (!validSingleLineText(layer.name)) {
                error = "expected a non-empty overlay layer name on one line without null bytes";
                return false;
            }
            if (layer.data.columns() != data.columns() || layer.data.rows() != data.rows()) {
                error = "layer '" + layer.name + "' must match the base grid dimensions";
                return false;
            }
        }
        if (markers.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "too many markers";
            return false;
        }
        std::unordered_set<std::string> names;
        for (const auto& marker : markers) {
            if (!validateMarker(marker, data.columns(), data.rows(), names, error)) {
                return false;
            }
        }

        try {
            if (!hasFilename(settings.tilesetPath) || !validSingleLineText(settings.tilesetPath.generic_u8string())) {
                error = "expected a tileset filename on one line without null bytes";
                return false;
            }

            const auto destination = std::filesystem::absolute(path);
            const auto directory = std::filesystem::weakly_canonical(destination.parent_path());
            const auto tileset = std::filesystem::weakly_canonical(std::filesystem::absolute(settings.tilesetPath));
            const auto relative = tileset.lexically_relative(directory);
            const auto reference = (relative.empty() ? tileset : relative).generic_u8string();
            if (!validSingleLineText(reference)) {
                error = "expected a tileset path on one line without null bytes";
                return false;
            }

            std::ostringstream header;
            header.imbue(std::locale::classic());
            auto version = layers.empty() ? SINGLE_GRID_VERSION : LAYERED_VERSION;
            if (!markers.empty()) {
                version = MARKERS_VERSION;
            }
            header << FORMAT << ' ' << version << '\n'
                   << "tileset " << std::quoted(reference) << '\n'
                   << "tile_size " << settings.tileSize << '\n'
                   << "tileset_columns " << settings.tilesetColumns << '\n'
                   << "solid_ids";
            for (int id : settings.solidTiles) {
                header << ' ' << id;
            }
            header << '\n';
            if (version != SINGLE_GRID_VERSION) {
                header << "size " << data.columns() << ' ' << data.rows() << '\n'
                       << "layers " << layers.size() << '\n';
            }
            header << "grid\n";

            std::vector<TilemapData::CsvSection> extraSections;
            extraSections.reserve(layers.size());
            for (const auto& layer : layers) {
                std::ostringstream declaration;
                declaration << "layer " << std::quoted(layer.name) << ' ' << (layer.collidable ? '1' : '0') << '\n';
                extraSections.push_back({declaration.str(), layer.data});
            }

            std::ostringstream trailer;
            trailer.imbue(std::locale::classic());
            if (!markers.empty()) {
                trailer << "markers " << markers.size() << '\n';
                for (const auto& marker : markers) {
                    trailer << "marker " << std::quoted(marker.name) << ' ' << marker.column << ' ' << marker.row << '\n';
                }
            }
            return data.saveCsv(destination, error, mode, header.str(), extraSections, trailer.str());
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }
}
