#include "Scene2DAsset.h"
#include "AssetManager.h"
#include "core/SceneInstance2D.h"
#include "graphics/Sprite2D.h"
#include "graphics/Tilemap2D.h"

#include <algorithm>
#include <system_error>
#include <unordered_map>

namespace Tweny2 {
    namespace {
        namespace fs = std::filesystem;

        constexpr std::size_t MAX_LINKED_NODES = 1000000;

        struct LinkedScene;

        struct SceneLinks {
            std::vector<const LinkedScene*> links;
            std::size_t expandedNodes = 0;
            int depth = 0;
        };

        struct LinkedScene {
            Scene2DAsset asset;
            SceneLinks children;
        };

        fs::path sceneIdentity(const fs::path& path) {
            return fs::weakly_canonical(fs::absolute(path));
        }

        bool sameFile(const fs::path& first, const fs::path& second) {
            std::error_code fileError;
            return first == second || fs::equivalent(first, second, fileError);
        }

        class SceneResolver {
        public:
            explicit SceneResolver(const fs::path& owner) {
                if (!owner.empty()) {
                    m_active.push_back(sceneIdentity(owner));
                }
            }

            bool resolve(const Scene2DAsset& asset, int rootDepth, SceneLinks& resolved, std::string& error) {
                std::vector<int> depths;
                depths.reserve(asset.nodes.size());
                for (std::size_t index = 0; index < asset.nodes.size(); ++index) {
                    const auto& node = asset.nodes[index];
                    const int depth = node.parent < 0 ? 1 : depths[static_cast<std::size_t>(node.parent)] + 1;
                    depths.push_back(depth);
                    resolved.depth = std::max(resolved.depth, depth);
                    if (rootDepth + depth > MAX_SCENE_DEPTH) {
                        return depthError(node, error);
                    }
                    if (!node.scenePath) {
                        continue;
                    }

                    const int contentDepth = depth + 1;
                    if (rootDepth + contentDepth > MAX_SCENE_DEPTH) {
                        return depthError(node, error);
                    }
                    const auto* linked = resolveLink(node, rootDepth + contentDepth, error);
                    if (!linked) {
                        return false;
                    }
                    const int combined = contentDepth + linked->children.depth;
                    if (rootDepth + combined > MAX_SCENE_DEPTH) {
                        return depthError(node, error);
                    }

                    const auto available = MAX_LINKED_NODES - resolved.expandedNodes;
                    const auto linkedNodes = linked->asset.nodes.size();
                    if (linkedNodes >= available || linked->children.expandedNodes >= available - linkedNodes) {
                        error = "linked scenes expand beyond " + std::to_string(MAX_LINKED_NODES) + " nodes";
                        return false;
                    }
                    resolved.expandedNodes += 1 + linkedNodes + linked->children.expandedNodes;
                    resolved.depth = std::max(resolved.depth, combined);
                    if (resolved.links.empty()) {
                        resolved.links.resize(asset.nodes.size());
                    }
                    resolved.links[index] = linked;
                }
                return true;
            }

        private:
            static bool depthError(const Scene2DNodeData& node, std::string& error) {
                error = "composed scene hierarchy exceeds " + std::to_string(MAX_SCENE_DEPTH) +
                        " levels at node '" + node.name + "'";
                return false;
            }

            const LinkedScene* resolveLink(const Scene2DNodeData& node, int rootDepth, std::string& error) {
                const auto path = sceneIdentity(*node.scenePath);
                if (std::any_of(m_active.begin(), m_active.end(), [&](const fs::path& active) {
                        return sameFile(path, active);
                    })) {
                    error = "scene link cycle at '" + path.u8string() + "' for node '" + node.name + "'";
                    return nullptr;
                }
                const auto cached = m_definitions.find(path);
                if (cached != m_definitions.end()) {
                    return &cached->second;
                }

                LinkedScene linked;
                if (!linked.asset.load(path, error)) {
                    error = "could not load linked scene '" + path.u8string() + "' for node '" + node.name + "': " + error;
                    return nullptr;
                }
                m_active.push_back(path);
                const bool valid = resolve(linked.asset, rootDepth, linked.children, error);
                m_active.pop_back();
                if (!valid) {
                    return nullptr;
                }
                // Cache definitions only after resolution succeeds. Each mount creates its own nodes.
                return &m_definitions.emplace(path, std::move(linked)).first->second;
            }

            std::vector<fs::path> m_active;
            std::unordered_map<fs::path, LinkedScene> m_definitions;
        };

        Texture* loadSpriteTexture(const Scene2DNodeData& node, AssetManager& assets,
                                   SDL_Renderer* renderer, std::string& error) {
            if (!renderer) {
                error = "an SDL renderer is required for sprite '" + node.name + "'";
                return nullptr;
            }

            const auto& sprite = *node.sprite;
            const auto path = std::filesystem::weakly_canonical(std::filesystem::absolute(sprite.texturePath));
            const auto filename = path.u8string();
            auto* texture = assets.loadTexture(renderer, path.generic_u8string(), filename);
            if (!texture || !texture->isValid()) {
                error = "could not load texture '" + filename + "' for sprite '" + node.name + "'";
                return nullptr;
            }
            if (sprite.region) {
                const auto& region = *sprite.region;
                if (region.x > texture->getWidth() - region.w || region.y > texture->getHeight() - region.h) {
                    error = "sprite '" + node.name + "' has a region outside texture '" + filename + "'";
                    return nullptr;
                }
            }
            return texture;
        }

        bool buildNodes(const Scene2DAsset& asset, const SceneLinks& links, Node2D& root, AssetManager& assets,
                        SDL_Renderer* renderer, std::string& error) {
            std::vector<Node2D*> instances;
            instances.reserve(asset.nodes.size());
            for (std::size_t index = 0; index < asset.nodes.size(); ++index) {
                const auto& data = asset.nodes[index];
                auto& parent = data.parent == -1 ? root : *instances[static_cast<std::size_t>(data.parent)];
                Node2D* instance;
                if (data.sprite) {
                    auto* texture = loadSpriteTexture(data, assets, renderer, error);
                    if (!texture) {
                        return false;
                    }
                    auto& sprite = parent.addChild<Sprite2D>(texture);
                    sprite.setOrigin(data.sprite->origin);
                    sprite.setRegion(data.sprite->region);
                    if (data.sprite->animation && !sprite.setAnimation(*data.sprite->animation)) {
                        error = "sprite '" + data.name + "' has an animation strip outside texture '" +
                                data.sprite->texturePath.u8string() + "'";
                        return false;
                    }
                    instance = &sprite;
                } else if (data.tilemapPath) {
                    Tilemap map;
                    if (!map.loadAsset(*data.tilemapPath, assets, renderer, error)) {
                        error = "could not load tilemap '" + data.tilemapPath->u8string() + "' for node '" +
                                data.name + "': " + error;
                        return false;
                    }
                    instance = &parent.addChild<Tilemap2D>(std::move(map));
                } else if (data.scenePath) {
                    auto& mount = parent.addChild<SceneInstance2D>();
                    const auto& linked = *links.links[index];
                    if (!buildNodes(linked.asset, linked.children, *mount.content(), assets, renderer, error)) {
                        error += " in linked scene '" + data.scenePath->u8string() + "'";
                        return false;
                    }
                    instance = &mount;
                } else {
                    instance = &parent.addChild<Node2D>();
                }
                instance->setName(data.name);
                instance->localTransform() = data.transform;
                instance->setVisible(data.visible);
                instances.push_back(instance);
            }
            return true;
        }
    }

    bool Scene2DAsset::validateSceneLinks(const fs::path& owner, std::string& error) const {
        if (!validate(error)) {
            return false;
        }

        try {
            SceneResolver resolver(owner);
            SceneLinks links;
            return resolver.resolve(*this, 0, links, error);
        } catch (const fs::filesystem_error& fileError) {
            error = fileError.what();
            return false;
        }
    }

    std::unique_ptr<Scene2D> Scene2DAsset::instantiate(AssetManager& assets, SDL_Renderer* renderer, std::string& error,
                                                      const fs::path& owner) const {
        if (!validate(error)) {
            return nullptr;
        }

        try {
            SceneResolver resolver(owner);
            SceneLinks links;
            if (!resolver.resolve(*this, 0, links, error)) {
                return nullptr;
            }
            auto scene = std::make_unique<Scene2D>(renderer);
            if (!buildNodes(*this, links, scene->root(), assets, renderer, error)) {
                return nullptr;
            }
            error.clear();
            return scene;
        } catch (const fs::filesystem_error& fileError) {
            error = fileError.what();
            return nullptr;
        }
    }
}
