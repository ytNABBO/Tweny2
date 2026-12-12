#include "Scene2DAsset.h"
#include "AssetManager.h"
#include "graphics/Sprite2D.h"
#include "graphics/Tilemap2D.h"

namespace Tweny2 {
    namespace {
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
    }

    std::unique_ptr<Scene2D> Scene2DAsset::instantiate(AssetManager& assets, SDL_Renderer* renderer,
                                                      std::string& error) const {
        if (!validate(error)) {
            return nullptr;
        }

        auto scene = std::make_unique<Scene2D>(renderer);
        std::vector<Node2D*> instances;
        instances.reserve(nodes.size());
        try {
            for (const auto& data : nodes) {
                auto& parent = data.parent == -1 ? scene->root() : *instances[static_cast<std::size_t>(data.parent)];
                Node2D* instance;
                if (data.sprite) {
                    auto* texture = loadSpriteTexture(data, assets, renderer, error);
                    if (!texture) {
                        return nullptr;
                    }
                    auto& sprite = parent.addChild<Sprite2D>(texture);
                    sprite.setOrigin(data.sprite->origin);
                    sprite.setRegion(data.sprite->region);
                    if (data.sprite->animation && !sprite.setAnimation(*data.sprite->animation)) {
                        error = "sprite '" + data.name + "' has an animation strip outside texture '" +
                                data.sprite->texturePath.u8string() + "'";
                        return nullptr;
                    }
                    instance = &sprite;
                } else if (data.tilemapPath) {
                    Tilemap map;
                    if (!map.loadAsset(*data.tilemapPath, assets, renderer, error)) {
                        error = "could not load tilemap '" + data.tilemapPath->u8string() + "' for node '" +
                                data.name + "': " + error;
                        return nullptr;
                    }
                    instance = &parent.addChild<Tilemap2D>(std::move(map));
                } else {
                    instance = &parent.addChild<Node2D>();
                }
                instance->setName(data.name);
                instance->localTransform() = data.transform;
                instance->setVisible(data.visible);
                instances.push_back(instance);
            }
        } catch (const std::filesystem::filesystem_error& fileError) {
            error = fileError.what();
            return nullptr;
        }

        error.clear();
        return scene;
    }
}
