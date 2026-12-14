#include "Scene2DAsset.h"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace Tweny2 {
    namespace {
        constexpr std::string_view FORMAT = "TWENY2_SCENE";
        constexpr std::string_view BASE_VERSION = "1";
        constexpr std::string_view TILEMAP_VERSION = "2";
        constexpr std::string_view ANIMATION_VERSION = "3";
        constexpr std::string_view SCENE_INSTANCE_VERSION = "4";

        bool validText(std::string_view text) {
            return !text.empty() && text.find_first_of("\r\n") == text.npos && text.find('\0') == text.npos;
        }

        bool validFilename(const std::filesystem::path& path) {
            const auto filename = path.filename();
            using Character = std::filesystem::path::value_type;
            const auto& text = path.native();
            return !filename.empty() && filename != "." && filename != ".." &&
                   text.find(Character{}) == text.npos && text.find(Character{'\r'}) == text.npos &&
                   text.find(Character{'\n'}) == text.npos;
        }

        bool atTokenEnd(std::istringstream& line) {
            if (line.eof()) {
                return true;
            }
            const int next = line.peek();
            return next == std::char_traits<char>::eof() || std::isspace(static_cast<char>(next), line.getloc());
        }

        bool atLineEnd(std::istringstream& line) {
            line >> std::ws;
            return line.eof();
        }

        bool readQuoted(std::istringstream& line, std::string& text) {
            line >> std::ws;
            return line.peek() == '"' && (line >> std::quoted(text)) && atTokenEnd(line);
        }

        template<class Number>
        bool readNumber(std::istringstream& line, Number& number) {
            return (line >> number) && atTokenEnd(line);
        }

        bool readSprite(std::istringstream& line, Scene2DSpriteData& sprite, bool animated, std::string& error) {
            std::string texture;
            if (!readQuoted(line, texture) || !validText(texture) ||
                !readNumber(line, sprite.origin.x) || !readNumber(line, sprite.origin.y)) {
                error = "expected a quoted texture filename and two sprite origin coordinates";
                return false;
            }
            sprite.texturePath = std::filesystem::u8path(texture);
            if (!animated && atLineEnd(line)) {
                return true;
            }
            SDL_Rect region;
            if (!readNumber(line, region.x) || !readNumber(line, region.y) ||
                !readNumber(line, region.w) || !readNumber(line, region.h)) {
                error = "expected four integers for the sprite region";
                return false;
            }
            sprite.region = region;
            if (animated) {
                auto& animation = sprite.animation.emplace();
                if (!readNumber(line, animation.frameCount) || !readNumber(line, animation.secondsPerFrame)) {
                    error = "expected a frame count and seconds per frame after the first frame region";
                    return false;
                }
            }
            if (!atLineEnd(line)) {
                error = "unexpected data after the sprite declaration";
                return false;
            }
            return true;
        }

        bool readNode(std::istringstream& line, std::string_view version, Scene2DNodeData& node, std::string& error) {
            std::string kind;
            line >> kind;
            const bool animated = kind == "animated_sprite";
            if (kind == "tilemap" && version == BASE_VERSION) {
                error = "tilemap nodes require scene version 2 or later";
                return false;
            }
            if (animated && (version == BASE_VERSION || version == TILEMAP_VERSION)) {
                error = "animated sprites require scene version 3 or later";
                return false;
            }
            if (kind == "scene_instance" && version != SCENE_INSTANCE_VERSION) {
                error = "scene instances require scene version 4";
                return false;
            }
            if (kind != "node" && kind != "sprite" && kind != "tilemap" && kind != "scene_instance" && !animated) {
                error = "unknown scene node declaration '" + kind + "'";
                return false;
            }
            auto& transform = node.transform;
            std::string visible;
            if (!readNumber(line, node.parent) || !readQuoted(line, node.name) ||
                !readNumber(line, transform.position.x) || !readNumber(line, transform.position.y) ||
                !readNumber(line, transform.rotation) || !readNumber(line, transform.scale) ||
                !(line >> visible) || (visible != "0" && visible != "1")) {
                error = "expected a parent index, quoted name, position, rotation, scale, and visibility (0 or 1)";
                return false;
            }
            node.visible = visible == "1";
            if (kind == "sprite" || animated) {
                return readSprite(line, node.sprite.emplace(), animated, error);
            }
            if (kind == "tilemap" || kind == "scene_instance") {
                std::string filename;
                const bool linkedScene = kind == "scene_instance";
                if (!readQuoted(line, filename) || !validText(filename) || !atLineEnd(line)) {
                    error = linkedScene ? "expected a quoted linked scene filename on one line" :
                                          "expected a quoted tilemap filename on one line";
                    return false;
                }
                auto& path = linkedScene ? node.scenePath : node.tilemapPath;
                path = std::filesystem::u8path(filename);
                return true;
            }
            if (!atLineEnd(line)) {
                error = "unexpected data after the node declaration";
                return false;
            }
            return true;
        }

        bool validateSprite(const Scene2DSpriteData& sprite, std::string& error) {
            if (!validFilename(sprite.texturePath)) {
                error = "expected a texture filename on one line without null bytes";
                return false;
            }
            if (!std::isfinite(sprite.origin.x) || !std::isfinite(sprite.origin.y)) {
                error = "sprite origin coordinates must be finite";
                return false;
            }
            constexpr int limit = std::numeric_limits<int>::max();
            if (sprite.region) {
                const auto& region = *sprite.region;
                if (region.x < 0 || region.y < 0 || region.w <= 0 || region.h <= 0 ||
                    region.x > limit - region.w || region.y > limit - region.h) {
                    error = "sprite regions need non-negative coordinates and positive dimensions within integer range";
                    return false;
                }
            }
            if (sprite.animation) {
                if (!sprite.region) {
                    error = "an animated sprite needs a region for its first frame";
                    return false;
                }
                const auto& animation = *sprite.animation;
                if (animation.frameCount < 2 || !std::isfinite(animation.secondsPerFrame) ||
                    animation.secondsPerFrame <= 0.0f) {
                    error = "sprite animation needs at least two frames and positive, finite seconds per frame";
                    return false;
                }
                const auto& region = *sprite.region;
                if (animation.frameCount > (limit - region.x) / region.w) {
                    error = "the horizontal sprite animation strip exceeds the integer range";
                    return false;
                }
            }
            return true;
        }

        class TreeValidation {
        public:
            bool addNode(const Scene2DNodeData& node, std::string& error) {
                const auto parentIndex = static_cast<std::size_t>(node.parent);
                if (node.parent < -1 || (node.parent >= 0 && parentIndex >= m_depths.size())) {
                    error = "parent must be -1 or the index of an earlier node";
                    return false;
                }
                const int depth = node.parent == -1 ? 1 : m_depths[parentIndex] + 1;
                if (depth > MAX_SCENE_DEPTH) {
                    error = "scene hierarchy exceeds " + std::to_string(MAX_SCENE_DEPTH) + " levels";
                    return false;
                }
                if (!validText(node.name)) {
                    error = "expected a non-empty node name on one line without null bytes";
                    return false;
                }
                if (!m_names.emplace(node.parent, node.name).second) {
                    error = "duplicate sibling name '" + node.name + "'";
                    return false;
                }
                const auto& transform = node.transform;
                if (!std::isfinite(transform.position.x) || !std::isfinite(transform.position.y) ||
                    !std::isfinite(transform.rotation) || !std::isfinite(transform.scale)) {
                    error = "node transforms must be finite";
                    return false;
                }
                const int assets = node.sprite.has_value() + node.tilemapPath.has_value() + node.scenePath.has_value();
                if (assets > 1) {
                    error = "a node can reference only one sprite, tilemap, or scene";
                    return false;
                }
                if (node.sprite && !validateSprite(*node.sprite, error)) {
                    return false;
                }
                if (node.tilemapPath && !validFilename(*node.tilemapPath)) {
                    error = "expected a tilemap filename on one line without null bytes";
                    return false;
                }
                if (node.scenePath && !validFilename(*node.scenePath)) {
                    error = "expected a linked scene filename on one line without null bytes";
                    return false;
                }
                m_depths.push_back(depth);
                return true;
            }

        private:
            std::vector<int> m_depths;
            std::set<std::pair<int, std::string>> m_names;
        };

        std::string location(const std::filesystem::path& path, std::size_t lineNumber) {
            return " at line " + std::to_string(lineNumber) + " in '" + path.u8string() + "'";
        }

        bool resolveReference(std::filesystem::path& path, const std::filesystem::path& directory,
                              std::string_view kind, std::string& error) {
            std::error_code fileError;
            auto resolved = std::filesystem::weakly_canonical(directory / path, fileError);
            if (fileError || !resolved.is_absolute() || !validFilename(resolved)) {
                error = "could not resolve " + std::string(kind) + " '" + path.u8string() + "'";
                return false;
            }
            path = std::move(resolved);
            return true;
        }

        bool writeReference(std::ostream& data, const std::filesystem::path& path,
                            const std::filesystem::path& directory, std::string_view kind, std::string& error) {
            const auto absolute = std::filesystem::weakly_canonical(std::filesystem::absolute(path));
            const auto relative = absolute.lexically_relative(directory);
            const auto& reference = relative.empty() ? absolute : relative;
            if (!validFilename(reference)) {
                error = "could not encode " + std::string(kind) + " filename '" + path.u8string() + "'";
                return false;
            }
            data << ' ' << std::quoted(reference.generic_u8string());
            return true;
        }

        std::string_view requiredVersion(const std::vector<Scene2DNodeData>& nodes) {
            auto version = BASE_VERSION;
            for (const auto& node : nodes) {
                if (node.scenePath) {
                    return SCENE_INSTANCE_VERSION;
                }
                if (node.sprite && node.sprite->animation) {
                    version = ANIMATION_VERSION;
                } else if (node.tilemapPath && version == BASE_VERSION) {
                    version = TILEMAP_VERSION;
                }
            }
            return version;
        }
    }

    bool Scene2DAsset::validate(std::string& error) const {
        TreeValidation tree;
        for (const auto& node : nodes) {
            if (!tree.addNode(node, error)) {
                return false;
            }
        }
        error.clear();
        return true;
    }

    bool Scene2DAsset::load(const std::filesystem::path& path, std::string& error) {
        try {
            if (!validFilename(path)) {
                error = "expected a scene filename on one line without null bytes";
                return false;
            }
            std::error_code fileError;
            const auto source = std::filesystem::canonical(path, fileError);
            if (fileError || !std::filesystem::is_regular_file(source, fileError)) {
                error = "could not open scene '" + path.u8string() + "'";
                if (fileError) {
                    error += ": " + fileError.message();
                }
                return false;
            }
            std::ifstream file(source, std::ios::binary);
            if (!file) {
                error = "could not open scene '" + path.u8string() + "'";
                return false;
            }

            std::string text;
            std::istringstream line;
            line.imbue(std::locale::classic());
            std::string format;
            std::string version;
            std::getline(file, text);
            line.str(text);
            if (!(line >> format >> version) || format != FORMAT ||
                (version != BASE_VERSION && version != TILEMAP_VERSION && version != ANIMATION_VERSION &&
                 version != SCENE_INSTANCE_VERSION) ||
                !atLineEnd(line)) {
                error = "expected a TWENY2_SCENE header with version 1, 2, 3, or 4" + location(path, 1);
                return false;
            }
            const auto directory = source.parent_path();

            Scene2DAsset next;
            TreeValidation tree;
            std::size_t lineNumber = 1;
            while (std::getline(file, text)) {
                ++lineNumber;
                const auto first = text.find_first_not_of(" \t\r\f\v");
                if (first == text.npos || text[first] == '#') {
                    continue;
                }
                line.clear();
                line.str(text);
                Scene2DNodeData node;
                if (!readNode(line, version, node, error) || !tree.addNode(node, error) ||
                    (node.sprite && !resolveReference(node.sprite->texturePath, directory, "texture", error)) ||
                    (node.tilemapPath && !resolveReference(*node.tilemapPath, directory, "tilemap", error)) ||
                    (node.scenePath && !resolveReference(*node.scenePath, directory, "linked scene", error))) {
                    error += location(path, lineNumber);
                    return false;
                }
                next.nodes.push_back(std::move(node));
            }
            if (file.bad() || !file.eof()) {
                error = "could not read scene '" + path.u8string() + "'";
                return false;
            }
            *this = std::move(next);
            error.clear();
            return true;
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }

    bool Scene2DAsset::save(const std::filesystem::path& path, std::string& error, AssetSaveMode mode) const {
        if (!validate(error)) {
            return false;
        }
        try {
            if (!validFilename(path)) {
                error = "expected a scene filename on one line without null bytes";
                return false;
            }
            const auto destination = std::filesystem::absolute(path);
            const auto version = requiredVersion(nodes);
            if (version == SCENE_INSTANCE_VERSION && !validateSceneLinks(destination, error)) {
                return false;
            }
            const auto directory = std::filesystem::weakly_canonical(destination.parent_path());
            std::ostringstream data;
            data.imbue(std::locale::classic());
            data << FORMAT << ' ' << version << '\n'
                 << std::setprecision(std::numeric_limits<float>::max_digits10);
            for (const auto& node : nodes) {
                const auto& transform = node.transform;
                const char* kind = node.scenePath ? "scene_instance" : node.tilemapPath ? "tilemap" : "node";
                if (node.sprite) {
                    kind = node.sprite->animation ? "animated_sprite" : "sprite";
                }
                data << kind << ' ' << node.parent << ' ' << std::quoted(node.name) << ' '
                     << transform.position.x << ' ' << transform.position.y << ' ' << transform.rotation << ' '
                     << transform.scale << ' ' << (node.visible ? '1' : '0');
                if (node.sprite) {
                    const auto& sprite = *node.sprite;
                    if (!writeReference(data, sprite.texturePath, directory, "texture", error)) {
                        return false;
                    }
                    data << ' ' << sprite.origin.x << ' ' << sprite.origin.y;
                    if (sprite.region) {
                        const auto& region = *sprite.region;
                        data << ' ' << region.x << ' ' << region.y << ' ' << region.w << ' ' << region.h;
                    }
                    if (sprite.animation) {
                        data << ' ' << sprite.animation->frameCount << ' ' << sprite.animation->secondsPerFrame;
                    }
                }
                if (node.tilemapPath && !writeReference(data, *node.tilemapPath, directory, "tilemap", error)) {
                    return false;
                }
                if (node.scenePath && !writeReference(data, *node.scenePath, directory, "linked scene", error)) {
                    return false;
                }
                data << '\n';
            }
            if (!data) {
                error = "could not encode scene '" + path.u8string() + "'";
                return false;
            }
            const std::string text = data.str();
            return writeAssetFile(destination, error, mode, "scene", [&](std::FILE* file) {
                return writeAssetText(file, text);
            });
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }
}
