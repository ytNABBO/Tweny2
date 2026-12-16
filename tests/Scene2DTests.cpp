#define SDL_MAIN_HANDLED
#include "assets/AssetManager.h"
#include "assets/Scene2DAsset.h"
#include "core/Scene2D.h"
#include "core/SceneInstance2D.h"
#include "graphics/Sprite2D.h"
#include "graphics/Texture.h"
#include "graphics/Tilemap2D.h"
#include "graphics/TilemapAsset.h"
#include "../tools/scene-editor/SceneDocument.h"
#include "../tools/scene-editor/SceneHierarchy.h"
#include "../tools/scene-editor/ScenePlaytest.h"
#include "../tools/scene-editor/SceneViewport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
    namespace fs = std::filesystem;

    void require(bool condition, const char* message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    bool at(SDL_FPoint actual, float x, float y) {
        return std::abs(actual.x - x) < 0.0001f && std::abs(actual.y - y) < 0.0001f;
    }

    struct DrawRecord {
        int id;
        Tweny2::Transform2D transform;
    };

    struct FrameLog {
        std::vector<int> updates;
        std::vector<DrawRecord> draws;
    };

    class ObservedNode final : public Tweny2::Node2D {
    public:
        ObservedNode(FrameLog& frame, int id) : m_frame(frame), m_id(id) {}

    protected:
        void onUpdate(float) override { m_frame.updates.push_back(m_id); }

        void onDraw(SDL_Renderer*, const Tweny2::Transform2D& transform) const override {
            m_frame.draws.push_back({m_id, transform});
        }

    private:
        FrameLog& m_frame;
        int m_id;
    };

    void testHierarchy(SDL_Renderer* renderer) {
        FrameLog frame;
        Tweny2::Scene2D scene(renderer);
        scene.root().localTransform() = {{10, 20}, 90, 2};
        auto& parent = scene.root().addChild<ObservedNode>(frame, 1);
        parent.localTransform() = {{5, 2}, 90, 0.5f};
        auto& child = parent.addChild<ObservedNode>(frame, 2);
        child.localTransform().position = {4, 3};
        scene.root().addChild<ObservedNode>(frame, 3);

        require(child.parent() == &parent, "Expected the direct parent of the child");
        require(at(child.worldTransform().position, 2, 27), "Expected inherited rotation, scale, and translation");
        require(at(child.worldTransform().transformPoint({2, 1}), 0, 26), "Expected the composed world transform");
        require(!scene.root().removeChild(child), "Removing a node requires its direct parent");

        scene.setViewOffset({1, 7});
        scene.update(0.01f);
        scene.render();
        require(frame.updates == std::vector<int>{1, 2, 3}, "Expected parent-first update order");
        require(frame.draws.size() == 3 && frame.draws[0].id == 1 && frame.draws[1].id == 2 && frame.draws[2].id == 3,
                "Expected parent-first draw order");
        require(at(frame.draws[1].transform.position, 1, 20), "Expected camera offset only in screen coordinates");
        require(at(child.worldTransform().position, 2, 27), "Rendering must preserve world coordinates");

        frame = {};
        parent.setVisible(false);
        scene.update(0.01f);
        scene.render();
        require(frame.updates == std::vector<int>{1, 2, 3}, "Hidden nodes still update");
        require(frame.draws.size() == 1 && frame.draws[0].id == 3, "A hidden parent hides its subtree");

        frame = {};
        require(scene.root().removeChild(parent), "Expected to remove a direct child and its subtree");
        scene.update(0.01f);
        require(frame.updates == std::vector<int>{3}, "A removed subtree must stop updating");
    }

    class MutationNode final : public Tweny2::Node2D {
    public:
        explicit MutationNode(Tweny2::Scene2D& scene) : m_scene(scene) {}

    protected:
        void onUpdate(float) override {
            require(!parent()->removeChild(*this), "Traversal must protect a node while its callback runs");
            bool rejected = false;
            try {
                m_scene.root().addChild<Tweny2::Node2D>();
            } catch (const std::logic_error&) {
                rejected = true;
            }
            require(rejected, "Adding a child from an update must preserve the traversed tree");
        }

    private:
        Tweny2::Scene2D& m_scene;
    };

    void testMutation(SDL_Renderer* renderer) {
        Tweny2::Scene2D scene(renderer);
        auto& node = scene.root().addChild<MutationNode>(scene);
        scene.update(0.01f);
        require(scene.root().removeChild(node), "The tree must accept changes after a callback completes");
    }

    std::array<Uint8, 4> pixelAt(SDL_Renderer* renderer, int x, int y) {
        const SDL_Rect region{x, y, 1, 1};
        std::array<Uint8, 4> pixel{};
        require(SDL_RenderReadPixels(renderer, &region, SDL_PIXELFORMAT_RGBA32, pixel.data(), 4) == 0,
                "Unable to read a rendered pixel");
        return pixel;
    }

    void testSprite(SDL_Renderer* renderer) {
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> atlas(
            SDL_CreateRGBSurfaceWithFormat(0, 8, 4, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        require(atlas != nullptr, "Unable to create the sprite fixture surface");
        const SDL_Rect greenRegion{4, 0, 4, 4};
        SDL_FillRect(atlas.get(), nullptr, SDL_MapRGB(atlas->format, 255, 0, 0));
        SDL_FillRect(atlas.get(), &greenRegion, SDL_MapRGB(atlas->format, 0, 255, 0));
        require(SDL_SaveBMP(atlas.get(), "scene-sprite.bmp") == 0, "Unable to write the sprite fixture");

        Tweny2::Texture texture;
        require(texture.load(renderer, "scene-sprite.bmp"), "Expected to load the sprite fixture");
        Tweny2::Scene2D scene(renderer);
        scene.setViewOffset({2, 3});
        auto& parent = scene.root().addChild<Tweny2::Node2D>();
        parent.localTransform() = {{32, 24}, 90, 2};
        auto& sprite = parent.addChild<Tweny2::Sprite2D>(&texture);
        sprite.localTransform().position = {3, 4};
        sprite.setRegion(greenRegion);
        sprite.setOrigin({1, 2});

        const std::array<Uint8, 4> green{0, 255, 0, 255};
        const std::array<Uint8, 4> black{0, 0, 0, 255};
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        scene.render();
        require(pixelAt(renderer, 22, 31) == green, "Expected the rotated atlas region at the adjusted pivot");
        require(pixelAt(renderer, 22, 23) == black, "Expected the background outside the rotated sprite");

        const auto bounds = parent.worldBounds();
        require(bounds && at({bounds->x, bounds->y}, 20, 28) && at({bounds->w, bounds->h}, 8, 8),
                "Group bounds must include the transformed sprite region and pivot");
        require(scene.root().pick({24, 34}) == &sprite && !scene.root().pick({24, 26}),
                "Picking must use the transformed sprite region and pivot");
        sprite.localTransform().rotation = -45.0f;
        require(scene.root().pick({24, 30}) == &sprite && !scene.root().pick({20, 26}),
                "Picking must exclude the empty corners of a rotated sprite's world bounds");
        sprite.localTransform().rotation = 0.0f;
        auto& front = scene.root().addChild<Tweny2::Sprite2D>(&texture);
        front.localTransform().position = {22, 32};
        require(scene.root().pick({24, 34}) == &front, "A later branch must pick before an earlier branch's child");
        front.setVisible(false);
        require(scene.root().pick({24, 34}) == &sprite, "Picking must skip a hidden drawable");
        scene.setViewScale(2.0f);
        SDL_RenderClear(renderer);
        scene.render();
        require(pixelAt(renderer, 44, 62) == green && pixelAt(renderer, 22, 31) == black &&
                at(sprite.worldTransform().position, 24, 30),
                "Camera zoom must scale the rendered sprite independently of world transforms");
        scene.setViewScale(1.0f);

        sprite.localTransform().scale = -1;
        SDL_RenderClear(renderer);
        scene.render();
        require(pixelAt(renderer, 22, 23) == green, "Expected negative scale to turn the sprite around its pivot");
        require(pixelAt(renderer, 22, 31) == black, "Expected the previous sprite position to clear");
        require(scene.root().pick({24, 26}) == &sprite && !scene.root().pick({24, 34}),
                "Picking must respect negative scale");
        parent.setVisible(false);
        require(!sprite.worldBounds() && !scene.root().worldBounds(), "Hidden ancestors must suppress drawable bounds");
        require(!sprite.pick({24, 26}) && !scene.root().pick({24, 26}), "Picking must skip hidden branches");
        texture.destroy();
    }

    std::string readText(const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    void testSceneAsset(SDL_Renderer* renderer) {
        const fs::path folder = "scene files";
        fs::create_directories(folder);
        const auto source = folder / "authored scene.tweny2scene";
        std::ofstream(source, std::ios::binary)
            << "TWENY2_SCENE 1\r\n"
            << "# Rotate and scale the group with its sprite.\r\n"
            << "node -1 \"Player root\" 32 24 90 2 1\r\n"
            << "sprite 0 \"Body \\\"main\\\"\" 3 4 0 1 1 \"../scene-sprite.bmp\" 1 2 4 0 4 4\r\n"
            << "node -1 \"Hidden root\" 0 0 0 1 0\r\n"
            << "node 2 \"Body \\\"main\\\"\" 0 0 0 1 1";

        std::string error;
        Tweny2::Scene2DAsset asset;
        if (!asset.load(source, error)) {
            throw std::runtime_error(error);
        }
        require(asset.nodes.size() == 4 && asset.nodes[1].sprite &&
                asset.nodes[1].sprite->texturePath == fs::canonical("scene-sprite.bmp"),
                "A scene must resolve its texture path from the scene directory");

        const auto copy = folder / "saved scene.tweny2scene";
        fs::remove(copy);
        require(asset.save(copy, error, Tweny2::AssetSaveMode::CreateNew), "Expected to save a new scene asset");
        const auto saved = readText(copy);
        require(saved.find("TWENY2_SCENE 1\n") == 0, "Sprite-only scenes must retain version 1 compatibility");
        require(saved.find("\"../scene-sprite.bmp\"") != std::string::npos, "Expected a portable texture reference");
        require(!asset.save(copy, error, Tweny2::AssetSaveMode::CreateNew) && readText(copy) == saved,
                "Creating a new scene must preserve an existing destination");
        require(asset.load(copy, error), "Expected to load the saved scene asset");

        const auto malformed = folder / "unsupported parent.tweny2scene";
        std::ofstream(malformed) << "TWENY2_SCENE 1\nnode 0 \"Bad parent\" 0 0 0 1 1\n";
        require(!asset.load(malformed, error) && error.find("line 2") != std::string::npos && asset.nodes.size() == 4,
                "A malformed load must report the record and preserve the scene asset");
        auto invalid = asset;
        invalid.nodes[2].name = "Player root";
        require(!invalid.save(copy, error) && readText(copy) == saved, "Duplicate siblings must fail before replacing a scene");

        Tweny2::AssetManager assets;
        {
            auto scene = asset.instantiate(assets, renderer, error);
            auto another = asset.instantiate(assets, renderer, error);
            require(scene && another, "Expected two independent instances of the scene asset");
            const auto* parent = scene->root().findChild("Player root");
            const auto* hidden = scene->root().findChild("Hidden root");
            require(parent && hidden && !hidden->isVisible(), "Expected names and visibility from the scene asset");
            const auto* child = parent->findChild("Body \"main\"");
            require(child && at(child->worldTransform().position, 24, 30) && hidden->findChild("Body \"main\""),
                    "Expected the sprite hierarchy and inherited transform from the saved scene");
            another->root().findChild("Player root")->localTransform().position.x += 8;
            require(at(child->worldTransform().position, 24, 30), "Editing a scene instance must preserve other instances");

            invalid = asset;
            invalid.nodes[1].sprite->region = SDL_Rect{6, 0, 4, 4};
            require(!invalid.instantiate(assets, renderer, error), "Atlas regions must fit the loaded texture");
            invalid.nodes[1].sprite->texturePath = folder / "missing texture.bmp";
            require(!invalid.instantiate(assets, renderer, error), "Expected scene loading to reject a missing texture");

            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            scene->setViewOffset({2, 3});
            scene->render();
            const std::array<Uint8, 4> green{0, 255, 0, 255};
            require(pixelAt(renderer, 22, 31) == green, "Expected the scene asset's sprite to render at its saved transform");
        }
        assets.clear();
    }

    void testScenePlaytest(Tweny2::Tilemap2D& map) {
        Tweny2SceneEditor::ScenePlaytest playtest;
        std::string error;
        require(!playtest.start(map, error), "Playtest must reject a hidden tilemap");
        map.setVisible(true);
        require(playtest.start(map, error), "Expected to start playtest on the visible tilemap");
        const SDL_Rect canvas{0, 0, 64, 64};
        const auto spawn = playtest.viewOffset(canvas);
        const auto marker = map.markerPosition("Player spawn");
        require(marker && at(spawn, marker->x - 32, marker->y - 32),
                "Playtest should center the scene on the walkable spawn marker");

        for (int step = 0; step < 24; ++step) {
            playtest.step(0, 1, 0.02f);
        }
        const auto blocked = playtest.viewOffset(canvas);
        require(std::abs(blocked.x - spawn.x) < 0.001f && blocked.y > spawn.y && blocked.y < spawn.y + 1.6f,
                "Down must move along the rotated map's local X until the overlay blocks the player");

        for (int step = 0; step < 24; ++step) {
            playtest.step(-1, 0, 0.02f);
        }
        for (int step = 0; step < 24; ++step) {
            playtest.step(0, 1, 0.02f);
        }
        const auto around = playtest.viewOffset(canvas);
        require(around.x < blocked.x - 7 && around.y > blocked.y + 8,
                "The player must be able to move past the rotated wall on walkable tiles");
    }

    void testAnimatedScene(SDL_Renderer* renderer) {
        const auto folder = fs::path("scene files");
        const auto path = folder / "animated sprite.tweny2scene";
        std::ofstream(path, std::ios::binary)
            << "TWENY2_SCENE 3\n"
            << "node -1 \"Runner group\" 32 24 90 2 1\n"
            << "animated_sprite 0 \"Runner\" 3 4 0 1 1 \"../scene-sprite.bmp\" 1 2 0 0 4 4 2 0.125\n";

        std::string error;
        Tweny2::Scene2DAsset asset;
        require(asset.load(path, error), "Expected to load a version 3 scene sprite animation");
        const auto saved = folder / "animated sprite copy.tweny2scene";
        require(asset.save(saved, error) && readText(saved) == readText(path),
                "Expected to preserve the first frame, count, timing and relative texture path");

        Tweny2::AssetManager assets;
        auto scene = asset.instantiate(assets, renderer, error);
        auto independent = asset.instantiate(assets, renderer, error);
        require(scene && independent, "Expected two independent animation instances");
        scene->setViewOffset({2, 3});
        independent->setViewOffset({2, 3});

        const std::array<Uint8, 4> red{255, 0, 0, 255};
        const std::array<Uint8, 4> green{0, 255, 0, 255};
        const auto frame = [&](Tweny2::Scene2D& instance) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            instance.render();
            return pixelAt(renderer, 22, 31);
        };
        require(frame(*scene) == red, "Animation must start with the first crop and retain the sprite transform and pivot");
        scene->update(0.375f);
        require(frame(*scene) == green && frame(*independent) == red,
                "A multi-frame update must loop and preserve the other instance's frame");
        scene->update(0.0625f);
        require(frame(*scene) == green, "A partial update must hold the current frame");
        scene->update(0.0625f);
        require(frame(*scene) == red, "Animation must carry elapsed time between updates and return to the first crop");

        auto invalid = asset;
        invalid.nodes[1].sprite->animation->frameCount = 3;
        require(!invalid.instantiate(assets, renderer, error) && error.find("Runner") != std::string::npos,
                "Reject an animation whose last frame exceeds the texture and report the node");
        invalid.nodes[1].sprite->animation->frameCount = 1;
        require(!invalid.save(saved, error) && readText(saved) == readText(path),
                "An invalid animation must preserve an existing destination");
        const auto oldVersionPath = folder / "unsupported animation version.tweny2scene";
        std::ofstream(oldVersionPath) << "TWENY2_SCENE 2\n"
            << "animated_sprite -1 \"Runner\" 0 0 0 1 1 \"../scene-sprite.bmp\" 0 0 0 0 4 4 2 0.125\n";
        require(!asset.load(oldVersionPath, error) && asset.nodes.size() == 2,
                "An animated row in an older format must leave the loaded scene intact");
        independent.reset();
        scene.reset();
        assets.clear();
    }

    void testLinkedScenes(SDL_Renderer* renderer) {
        const auto project = fs::path("linked project");
        const auto propPath = project / "props" / "lamp.tweny2scene";
        const auto roomPath = project / "rooms" / "kit.tweny2scene";
        const auto hostPath = project / "levels" / "host.tweny2scene";
        for (const auto& path : {propPath, roomPath, hostPath}) {
            fs::create_directories(path.parent_path());
        }
        std::ofstream(propPath) << "TWENY2_SCENE 3\n"
            << "animated_sprite -1 \"Lamp\" 5 0 0 1 1 \"../../scene-sprite.bmp\" 0 0 0 0 4 4 2 0.125\n";
        std::ofstream(roomPath) << "TWENY2_SCENE 4\n"
            << "scene_instance -1 \"Prop\" 4 0 0 1 1 \"../props/lamp.tweny2scene\"\n";
        std::ofstream(hostPath) << "TWENY2_SCENE 4\n"
            << "scene_instance -1 \"First\" 20 20 90 2 1 \"../rooms/kit.tweny2scene\"\n"
            << "scene_instance -1 \"Second\" 32 8 0 1 1 \"../rooms/kit.tweny2scene\"\n"
            << "node 0 \"Prop\" 12 0 0 1 1\n";

        Tweny2::Scene2DAsset asset;
        std::string error;
        require(asset.load(hostPath, error), "Expected to load linked scene declarations");
        const auto copy = hostPath.parent_path() / "host copy.tweny2scene";
        require(asset.save(copy, error) && readText(copy) == readText(hostPath),
                "Linked scenes should round-trip with source-relative paths and authored children");

        Tweny2::AssetManager assets;
        auto scene = asset.instantiate(assets, renderer, error, hostPath);
        require(scene != nullptr, "Expected the host scene and both nested links to instantiate");
        auto* first = dynamic_cast<Tweny2::SceneInstance2D*>(scene->root().findChild("First"));
        auto* second = dynamic_cast<Tweny2::SceneInstance2D*>(scene->root().findChild("Second"));
        require(first && second && first->content() && second->content() && first->content() != second->content(),
                "Each link must create an independent content root");
        auto* firstContent = first->content();
        firstContent->setName("Source contents");
        first->addChild<Tweny2::Node2D>();
        require(first->content() == firstContent, "Content lookup must identify the source root independently of its name");
        auto* linkedProp = dynamic_cast<Tweny2::SceneInstance2D*>(first->content()->findChild("Prop"));
        require(linkedProp && linkedProp->content() && linkedProp->content()->findChild("Lamp") && first->findChild("Prop"),
                "A linked child must be accessible alongside a same-named host child");
        const auto* lamp = linkedProp->content()->findChild("Lamp");
        require(at(lamp->worldTransform().position, 20, 38), "Nested scene content must inherit the host's transform");
        const auto firstBounds = first->worldBounds();
        require(firstBounds && at({firstBounds->x, firstBounds->y}, 12, 38) &&
                at({firstBounds->w, firstBounds->h}, 8, 8), "Framing a linked branch must find its nested visual bounds");

        const std::array<Uint8, 4> red{255, 0, 0, 255};
        const std::array<Uint8, 4> green{0, 255, 0, 255};
        const std::array<Uint8, 4> black{0, 0, 0, 255};
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        scene->render();
        require(pixelAt(renderer, 16, 42) == red && pixelAt(renderer, 42, 9) == red,
                "Both links must render the source scene's first frame");
        require(scene->root().pick({16, 42}) == lamp, "Picking must reach visible nested linked content");
        first->setVisible(false);
        scene->update(0.125f);
        SDL_RenderClear(renderer);
        scene->render();
        require(pixelAt(renderer, 16, 42) == black && pixelAt(renderer, 42, 9) == green,
                "Visibility and animated playback must work independently across linked instances");
        require(!scene->root().pick({16, 42}) && scene->root().pick({42, 9}),
                "Picking must respect each linked instance's visibility");

        const auto original = readText(hostPath);
        const auto backward = hostPath.parent_path() / "backward.tweny2scene";
        std::ofstream(backward) << "TWENY2_SCENE 4\nscene_instance -1 \"Host\" 0 0 0 1 1 \"host.tweny2scene\"\n";
        asset.nodes[0].scenePath = backward;
        require(!asset.validateSceneLinks(hostPath, error) && !error.empty(),
                "An in-memory edit must reject a link back to its saved owner");
        require(!asset.save(hostPath, error) && readText(hostPath) == original,
                "Saving a prospective cycle must preserve the previous file");
        scene.reset();
        assets.clear();
    }

    void testTilemapScene(SDL_Renderer* renderer) {
        const fs::path project = "tilemap project";
        const auto mapPath = project / "maps" / "room map.tweny2map";
        const auto scenePath = project / "scenes" / "room.tweny2scene";
        fs::create_directories(mapPath.parent_path());
        fs::create_directories(scenePath.parent_path());

        std::string error;
        Tweny2::TilemapData base;
        require(base.create(3, 2, error), "Unable to create the base map fixture");
        base.setTile(0, 0, 1);
        base.setTile(1, 0, 1);
        base.setTile(2, 0, 2);
        Tweny2::TilemapData overlay;
        require(overlay.create(3, 2, error), "Unable to create the overlay fixture");
        overlay.setTile(1, 0, 2);
        overlay.setTile(2, 1, 1);
        const Tweny2::TilemapSettings settings{"scene-sprite.bmp", 4, 2, {2}};
        require(Tweny2::TilemapAsset::save(mapPath, base, settings, {{"Objects", overlay, true}},
                                            {{"Player spawn", 0, 0}}, error),
                "Unable to save the layered tilemap fixture");

        Tweny2::Scene2DAsset asset;
        Tweny2::Scene2DNodeData group;
        group.name = "Level";
        group.transform = {{32, 20}, 90, 2};
        Tweny2::Scene2DNodeData mapNode;
        mapNode.parent = 0;
        mapNode.name = "Map";
        mapNode.transform.position = {1, 2};
        mapNode.tilemapPath = mapPath;
        Tweny2::Scene2DNodeData sprite;
        sprite.parent = 1;
        sprite.name = "Actor";
        sprite.transform.position = {8, 0};
        sprite.sprite = Tweny2::Scene2DSpriteData{"scene-sprite.bmp", {}, SDL_Rect{0, 0, 4, 4}};
        asset.nodes = {group, mapNode, sprite};

        require(asset.save(scenePath, error), "Unable to save a scene with a tilemap node");
        const auto saved = readText(scenePath);
        require(saved.find("TWENY2_SCENE 2\n") == 0 &&
                saved.find("tilemap 0 \"Map\" 1 2 0 1 1 \"../maps/room map.tweny2map\"") != std::string::npos,
                "Expected a version 2 scene with a portable map reference");
        require(asset.load(scenePath, error) && asset.nodes[1].tilemapPath == fs::canonical(mapPath),
                "Expected the map reference to resolve from the saved scene directory");
        auto invalid = asset;
        invalid.nodes[1].sprite = sprite.sprite;
        require(!invalid.validate(error), "A node must have only one drawable asset");
        const auto badPath = scenePath.parent_path() / "bad scene.tweny2scene";
        std::ofstream(badPath) << "TWENY2_SCENE 1\ntilemap -1 \"Map\" 0 0 0 1 1 \"../maps/room map.tweny2map\"\n";
        require(!asset.load(badPath, error) && error.find("line 2") != std::string::npos && asset.nodes.size() == 3,
                "A tilemap record in a version 1 scene must fail without replacing the asset");

        Tweny2::AssetManager assets;
        auto scene = asset.instantiate(assets, renderer, error);
        require(scene != nullptr, "Unable to instantiate a scene with a layered tilemap");
        auto* groupInstance = scene->root().findChild("Level");
        auto* map = groupInstance ? dynamic_cast<Tweny2::Tilemap2D*>(groupInstance->findChild("Map")) : nullptr;
        require(map && map->findChild("Actor"), "Expected a named tilemap node that can parent sprites");
        const auto marker = map->markerPosition("Player spawn");
        require(marker && at(*marker, 24, 26), "Expected the tilemap marker to use the node's world transform");
        require(!map->markerPosition("Missing"), "Unknown tilemap markers must return no position");
        require(map->tilemap().collides(5, 1, 1, 1) && map->tilemap().collides(9, 1, 1, 1) &&
                !map->tilemap().collides(1, 1, 1, 1), "Expected base and overlay solids in map-local coordinates");

        const std::array<Uint8, 4> red{255, 0, 0, 255};
        const std::array<Uint8, 4> green{0, 255, 0, 255};
        const std::array<Uint8, 4> black{0, 0, 0, 255};
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        scene->setViewOffset({2, 3});
        SDL_RenderClear(renderer);
        scene->render();
        require(pixelAt(renderer, 22, 23) == red && pixelAt(renderer, 22, 31) == green &&
                pixelAt(renderer, 22, 39) == red && pixelAt(renderer, 30, 23) == black,
                "Expected the transformed map base, overlay, and child sprite in draw order");
        require(scene->root().pick({24, 26}) == map && scene->root().pick({16, 42}) == map &&
                scene->root().pick({24, 42}) == map->findChild("Actor") && !scene->root().pick({16, 26}),
                "Picking must cover occupied base and overlay tiles, skip gaps, and prefer children");
        map->setVisible(false);
        SDL_RenderClear(renderer);
        scene->render();
        require(pixelAt(renderer, 22, 23) == black && pixelAt(renderer, 22, 39) == black,
                "Hiding a map node must also hide its child sprite");
        testScenePlaytest(*map);

        asset.nodes[1].tilemapPath = mapPath.parent_path() / "missing map.tweny2map";
        require(!asset.instantiate(assets, renderer, error) && error.find("Map") != std::string::npos,
                "Scene instantiation must identify the node with a missing tilemap");
    }

    std::size_t nodeIndex(const Tweny2SceneEditor::SceneDocument& document, std::string_view name, int parent) {
        const auto& nodes = document.asset().nodes;
        for (std::size_t index = 0; index < nodes.size(); ++index) {
            if (nodes[index].name == name && nodes[index].parent == parent) {
                return index;
            }
        }
        throw std::runtime_error("Missing scene node '" + std::string(name) + "'");
    }

    void testSceneHierarchyEdits() {
        const fs::path fixture = "hierarchy editing.tweny2scene";
        std::ofstream(fixture) << "TWENY2_SCENE 1\n"
            << "node -1 \"Left\" 32 20 90 2 1\n"
            << "node -1 \"Right\" 80 40 270 -0.5 1\n"
            << "node 0 \"Sign\" 5 4 25 0.75 1\n"
            << "node 1 \"Nook\" 3 8 15 2 1\n"
            << "node 2 \"Lamp\" 1 2 -8 2 0\n"
            << "node 0 \"Bench\" -2 1 0 1 1\n"
            << "node -1 \"Flat\" 0 0 0 0 1\n"
            << "node 1 \"Bench\" 8 2 0 1 1\n"
            << "node -1 \"Large rotation\" 0 0 360000000 1 1\n"
            << "node 8 \"Pointer\" 0 0 90 1 1\n"
            << "node -1 \"Larger rotation\" 0 0 1e16 1 1\n";

        Tweny2SceneEditor::SceneDocument document;
        std::string error;
        require(document.open(fixture, error), "Unable to open the hierarchy editing fixture");
        document.select(2);
        require(!document.canMoveSelectedSibling(false) && document.canMoveSelectedSibling(true),
                "Only later siblings may follow the first sibling");
        require(document.moveSelectedSibling(true), "Expected to move the sign after the bench");
        const auto left = static_cast<int>(nodeIndex(document, "Left", -1));
        auto sign = nodeIndex(document, "Sign", left);
        require(sign > nodeIndex(document, "Bench", left) && document.selected() == sign &&
                !document.canMoveSelectedSibling(true), "Reorder must preserve the branch selection and stop at its sibling boundary");
        require(nodeIndex(document, "Lamp", static_cast<int>(sign)) > sign && document.asset().validate(error),
                "Reorder must preserve children and keep parents before children in the asset");
        require(document.undo() && !document.dirty() && document.selected() == 2, "Undo must restore the saved order and selection");
        require(document.redo() && document.selected() == sign, "Redo must restore the moved branch and selection");

        const auto lamp = nodeIndex(document, "Lamp", static_cast<int>(sign));
        require(!document.reparentSelected(lamp, error) && !error.empty(), "Moving a branch under a descendant must fail");
        require(!document.reparentSelected(nodeIndex(document, "Flat", -1), error) && !error.empty(),
                "A parent with zero world scale must reject the move");
        require(document.reparentSelected(static_cast<std::size_t>(left), error) && document.selected() == sign,
                "Choosing the current parent must succeed without changing the branch");
        require(document.undo() && !document.dirty() && document.redo(), "Failed moves and same-parent moves must leave undo history intact");
        document.select(nodeIndex(document, "Bench", left));
        const auto right = nodeIndex(document, "Right", -1);
        require(!document.reparentSelected(right, error) && !error.empty(), "A duplicate sibling name must reject the move");
        document.select(nodeIndex(document, "Large rotation", -1));
        require(!document.reparentSelected(nodeIndex(document, "Larger rotation", -1), error) && !error.empty(),
                "Reject an angle that looks equivalent at the branch root but changes a descendant's orientation");
        document.select(sign);

        Tweny2::AssetManager assets;
        const auto originalScene = document.asset().instantiate(assets, nullptr, error);
        require(originalScene != nullptr, "Expected the original scene hierarchy to instantiate");
        const auto* originalParent = originalScene->root().findChild("Left");
        const auto* originalSign = originalParent ? originalParent->findChild("Sign") : nullptr;
        const auto* originalLamp = originalSign ? originalSign->findChild("Lamp") : nullptr;
        require(originalLamp != nullptr, "Expected the lamp to remain under the sign after sibling edits");
        const auto original = originalLamp->worldTransform();
        require(document.reparentSelected(right, error), "Expected to move the sign and its children to a different parent");
        const auto newRight = static_cast<int>(nodeIndex(document, "Right", -1));
        sign = nodeIndex(document, "Sign", newRight);
        require(document.selected() == sign && sign > nodeIndex(document, "Bench", newRight),
                "Reparent must select the relocated branch and append it to the destination siblings");
        require(document.save(fixture, Tweny2::AssetSaveMode::Replace, error) && document.open(fixture, error),
                "Expected to save and reopen the changed hierarchy");
        const auto reopened = document.asset().instantiate(assets, nullptr, error);
        require(reopened != nullptr, "Expected the saved hierarchy to instantiate");
        const auto* movedParent = reopened->root().findChild("Right");
        const auto* movedSign = movedParent ? movedParent->findChild("Sign") : nullptr;
        const auto* movedLamp = movedSign ? movedSign->findChild("Lamp") : nullptr;
        require(movedLamp && !movedLamp->isVisible(), "Reparenting must preserve the branch hierarchy and child properties");
        const auto relocated = movedLamp->worldTransform();
        const auto originalPoint = original.transformPoint({3, 5});
        require(at(relocated.position, original.position.x, original.position.y) &&
                at(relocated.transformPoint({3, 5}), originalPoint.x, originalPoint.y),
                "Reparenting under a rotated and negatively scaled parent must preserve the subtree's world transform");
    }

    void testSceneHierarchyCollapse() {
        const fs::path fixture = "hierarchy collapse.tweny2scene";
        std::ofstream(fixture) << "TWENY2_SCENE 1\n"
            << "node -1 \"Hall\" 0 0 0 1 1\n"
            << "node -1 \"Studio\" 0 0 0 1 1\n"
            << "node 0 \"Shelf\" 0 0 0 1 1\n"
            << "node 1 \"Shelf\" 0 0 0 1 1\n"
            << "node 0 \"Frame\" 0 0 0 1 1\n"
            << "node 2 \"Photo\" 0 0 0 1 1\n"
            << "node 3 \"Jar\" 0 0 0 1 1\n"
            << "node 4 \"Label\" 0 0 0 1 1\n";

        Tweny2SceneEditor::SceneDocument document;
        Tweny2SceneEditor::SceneHierarchy hierarchy;
        std::string error;
        require(document.open(fixture, error), "Unable to open the hierarchy collapse fixture");
        const auto rowsMatch = [&](std::initializer_list<std::size_t> order) {
            const auto rows = hierarchy.rows(document.asset());
            return std::equal(rows.begin(), rows.end(), order.begin(), order.end(),
                              [](const auto& row, std::size_t node) { return row.node == node; });
        };

        require(rowsMatch({0, 2, 5, 4, 7, 1, 3, 6}),
                "The hierarchy must show interleaved records in authored tree order");
        const auto rows = hierarchy.rows(document.asset());
        require(rows[0].depth == 0 && rows[0].hasChildren && !rows[0].collapsed &&
                rows[1].depth == 1 && rows[1].hasChildren &&
                rows[2].depth == 2 && !rows[2].hasChildren && !rows[2].collapsed,
                "Only authored branches with children should show disclosure arrows");
        require(!hierarchy.toggle(document.asset(), 5) && rowsMatch({0, 2, 5, 4, 7, 1, 3, 6}),
                "A leaf has no disclosure state to toggle");

        require(hierarchy.toggle(document.asset(), 2) && hierarchy.toggle(document.asset(), 4) &&
                rowsMatch({0, 2, 4, 1, 3, 6}),
                "Collapsing branches must hide their descendants and keep a same-named branch elsewhere open");
        const auto collapsed = hierarchy.rows(document.asset());
        require(collapsed[1].hasChildren && collapsed[1].collapsed,
                "A collapsed row must still show that it has children");
        require(hierarchy.toggle(document.asset(), 0) && rowsMatch({0, 1, 3, 6}),
                "Collapsing a parent must hide nested rows");
        require(!hierarchy.toggle(document.asset(), 0) && rowsMatch({0, 2, 4, 1, 3, 6}),
                "Reopening an ancestor must preserve nested collapse state");
        require(!hierarchy.reveal(document.asset(), 2) && rowsMatch({0, 2, 4, 1, 3, 6}),
                "Revealing an already visible collapsed row must keep its children hidden");
        require(hierarchy.toggle(document.asset(), 0) && hierarchy.reveal(document.asset(), 5) &&
                rowsMatch({0, 2, 5, 4, 1, 3, 6}) && !hierarchy.reveal(document.asset(), 5),
                "Revealing a descendant must open its ancestors while keeping other branches collapsed");

        document.select(0);
        require(document.moveSelectedSibling(true), "Expected to reorder the root branches");
        const auto hall = static_cast<int>(nodeIndex(document, "Hall", -1));
        const auto frame = nodeIndex(document, "Frame", hall);
        const auto reordered = hierarchy.rows(document.asset());
        require(frame != 4 && reordered.size() == 7 &&
                reordered.front().node == nodeIndex(document, "Studio", -1) &&
                reordered.back().node == frame && reordered.back().collapsed,
                "Collapse state must follow the branch when reordering changes its record index");
        hierarchy.reset();
        const auto expanded = hierarchy.rows(document.asset());
        require(expanded.size() == 8 && expanded.back().node == nodeIndex(document, "Label", static_cast<int>(frame)) &&
                std::none_of(expanded.begin(), expanded.end(), [](const auto& row) { return row.collapsed; }),
                "Resetting the hierarchy view must reopen every branch");
    }

    void testSceneHierarchySearch() {
        Tweny2::Scene2DAsset asset;
        const auto addNode = [&](int parent, std::string_view name) {
            auto& node = asset.nodes.emplace_back();
            node.parent = parent;
            node.name = name;
        };
        addNode(-1, "Fleet");
        addNode(-1, "Brass Lamp");
        addNode(0, "Parts");
        addNode(1, "Switch");
        addNode(2, u8"Café LAMP");
        addNode(0, "Table");
        addNode(2, "lamp shade");
        addNode(5, "Cabin");

        Tweny2SceneEditor::SceneHierarchy hierarchy;
        require(hierarchy.toggle(asset, 2) && hierarchy.toggle(asset, 0), "Expected to fold the search fixture");
        const auto results = hierarchy.rows(asset, "lAmP");
        const std::array<std::size_t, 5> order{0, 2, 4, 6, 1};
        const std::array depths{0, 1, 2, 2, 0};
        require(results.size() == order.size(), "Search must include only name matches and their ancestors");
        for (std::size_t index = 0; index < order.size(); ++index) {
            const auto& row = results[index];
            require(row.node == order[index] && row.depth == depths[index] && !row.collapsed &&
                    row.hasChildren == (index < 2) && row.matchesSearch == (index >= 2),
                    "Search must retain authored order and depth and distinguish matches from ancestors");
        }

        const auto literal = hierarchy.rows(asset, u8"fé LaM");
        require(literal.size() == 3 && literal.back().node == 4 && literal.back().matchesSearch &&
                hierarchy.rows(asset, u8"FÉ").empty() && hierarchy.rows(asset, "lantern").empty(),
                "Search must match ASCII substrings case-insensitively and compare other bytes literally");

        const auto restored = hierarchy.rows(asset);
        require(restored.size() == 3 && restored.front().node == 0 && restored.front().collapsed &&
                std::none_of(restored.begin(), restored.end(), [](const auto& row) { return row.matchesSearch; }),
                "Clearing search must restore the folded hierarchy without match markers");
        require(!hierarchy.toggle(asset, 0), "Expected to expand the ancestor after search");
        const auto reopened = hierarchy.rows(asset);
        require(reopened.size() == 6 && reopened[1].node == 2 && reopened[1].collapsed,
                "Searching inside a folded branch must preserve its nested folds");
    }

    void testDuplicateSceneBranch() {
        const auto project = fs::path("branch duplication project");
        const auto hostPath = project / "host.tweny2scene";
        const auto linkedPath = project / "linked lamp.tweny2scene";
        fs::create_directories(project);
        std::ofstream(linkedPath) << "TWENY2_SCENE 1\nnode -1 \"Linked light\" 4 5 0 1 1\n";
        std::ofstream(hostPath) << "TWENY2_SCENE 4\n"
            << "node -1 \"Level\" 31 44 14 0.75 1\n"
            << "node -1 \"Unrelated\" 0 0 0 1 1\n"
            << "node 0 \"Before\" 0 0 0 1 1\n"
            << "scene_instance 0 \"Fixture\" 9 -10 70 -2 0 \"linked lamp.tweny2scene\"\n"
            << "node 0 \"After\" 0 0 0 1 1\n"
            << "animated_sprite 3 \"Front\" 6 8 0 1 1 \"../scene-sprite.bmp\" 1 2 0 0 4 4 2 0.125\n"
            << "node 1 \"Unrelated child\" 0 0 0 1 1\n"
            << "tilemap 3 \"Map\" 0 0 0 1 1 \"../tilemap project/maps/room map.tweny2map\"\n"
            << "node 5 \"Hinge\" 3 2 45 2 0\n"
            << "node 0 \"Fixture Copy\" 0 0 0 1 1\n"
            << "node 1 \"Fixture Copy 2\" 0 0 0 1 1\n";

        Tweny2SceneEditor::SceneDocument document;
        std::string error;
        require(document.open(hostPath, error), "Expected to open the branch duplication fixture");
        const auto originalCount = document.asset().nodes.size();
        require(!document.duplicateSelected(error) && !error.empty() && !document.dirty() &&
                !document.canUndo() && !document.selected() && document.asset().nodes.size() == originalCount,
                "Duplicating the scene root must leave the document untouched");
        const auto selected = nodeIndex(document, "Fixture", 0);
        document.select(selected);
        require(document.duplicateSelected(error), "Expected to duplicate the selected linked branch");

        const auto level = static_cast<int>(nodeIndex(document, "Level", -1));
        const auto originalRoot = nodeIndex(document, "Fixture", level);
        const auto copyRoot = nodeIndex(document, "Fixture Copy 2", level);
        const auto& nodes = document.asset().nodes;
        require(document.selected() == copyRoot && document.dirty() && !document.canRedo() &&
                nodes.size() == originalCount + 4 && document.asset().validate(error),
                "Duplication must select the new root and add only the authored branch");
        require(nodeIndex(document, "Before", level) < originalRoot && originalRoot < copyRoot &&
                copyRoot < nodeIndex(document, "After", level) &&
                nodeIndex(document, "After", level) < nodeIndex(document, "Fixture Copy", level),
                "The copy must follow the source while preserving the other siblings' draw order");
        const auto& copiedRoot = nodes[copyRoot];
        require(copiedRoot.scenePath == fs::canonical(linkedPath) && !copiedRoot.visible &&
                at(copiedRoot.transform.position, 9, -10) && copiedRoot.transform.rotation == 70 &&
                copiedRoot.transform.scale == -2, "The copy must retain the linked source and its local transform");

        const auto front = nodeIndex(document, "Front", static_cast<int>(copyRoot));
        const auto map = nodeIndex(document, "Map", static_cast<int>(copyRoot));
        const auto hingeIndex = nodeIndex(document, "Hinge", static_cast<int>(front));
        const auto& hinge = nodes[hingeIndex];
        const auto originalFront = nodeIndex(document, "Front", static_cast<int>(originalRoot));
        require(nodeIndex(document, "Hinge", static_cast<int>(originalFront)) != hingeIndex,
                "The source must keep its own descendants");
        require(front < map && nodes[map].tilemapPath == fs::canonical("tilemap project/maps/room map.tweny2map") &&
                !hinge.visible && at(hinge.transform.position, 3, 2) && hinge.transform.rotation == 45 &&
                hinge.transform.scale == 2, "The copy must retain its nested hierarchy, draw order, and tilemap reference");
        const auto& sprite = nodes[front].sprite;
        const SDL_Rect region{0, 0, 4, 4};
        require(sprite && sprite->texturePath == fs::canonical("scene-sprite.bmp") && at(sprite->origin, 1, 2) &&
                sprite->region && SDL_RectEquals(&*sprite->region, &region) && sprite->animation &&
                sprite->animation->frameCount == 2 && sprite->animation->secondsPerFrame == 0.125f,
                "The copy must retain its sprite region, pivot, and animation");

        require(document.undo() && !document.dirty() && !document.canUndo() && document.canRedo() &&
                document.selected() == selected && document.asset().nodes.size() == originalCount,
                "One undo must remove the entire copy and restore source selection");
        require(document.redo() && document.dirty() && document.selected() == copyRoot &&
                document.asset().nodes.size() == originalCount + 4,
                "One redo must restore the entire copy and its selection");
    }

    void testSceneBranchClipboard() {
        const auto project = fs::path("branch clipboard project");
        const auto source = project / "workshop" / "source.tweny2scene";
        const auto destination = project / "gallery" / "levels" / "destination.tweny2scene";
        const auto linked = source.parent_path() / "light.tweny2scene";
        const auto linkedTarget = linked.parent_path() / "light settings.tweny2scene";
        fs::create_directories(source.parent_path());
        fs::create_directories(destination.parent_path());
        std::ofstream(linkedTarget) << "TWENY2_SCENE 1\nnode -1 \"Settings\" 0 0 0 1 1\n";
        std::ofstream(linked) << "TWENY2_SCENE 4\n"
            << "scene_instance -1 \"Light\" 4 5 0 1 1 \"light settings.tweny2scene\"\n";
        std::ofstream(source) << "TWENY2_SCENE 4\n"
            << "node -1 \"Workshop\" 31 44 14 0.75 1\n"
            << "node 0 \"Display\" 9 -10 70 -2 0\n"
            << "node -1 \"Unrelated\" 0 0 0 1 1\n"
            << "animated_sprite 1 \"Front\" 6 8 0 1 1 \"../../scene-sprite.bmp\" 1 2 0 0 4 4 2 0.125\n"
            << "node 2 \"Unrelated child\" 0 0 0 1 1\n"
            << "scene_instance 1 \"Lamp\" 4 5 0 1 1 \"light.tweny2scene\"\n"
            << "node 3 \"Hinge\" 3 2 45 2 0\n"
            << "tilemap 1 \"Map\" 0 0 0 1 1 \"../../tilemap project/maps/room map.tweny2map\"\n";
        std::ofstream(destination) << "TWENY2_SCENE 1\n"
            << "node -1 \"Gallery\" 12 -5 30 3 1\n"
            << "node 0 \"Display\" 0 0 0 1 1\n"
            << "node 0 \"Shelf\" 0 0 0 1 1\n";

        Tweny2SceneEditor::SceneDocument document;
        std::string error;
        require(document.open(source, error) && !document.copySelectedBranch(),
                "The scene root should have no branch to copy");
        const auto sourceRoot = nodeIndex(document, "Display", 0);
        const auto sourceFront = nodeIndex(document, "Front", static_cast<int>(sourceRoot));
        const auto sourceHinge = nodeIndex(document, "Hinge", static_cast<int>(sourceFront));
        document.select(sourceHinge);
        auto hinge = document.asset().nodes[sourceHinge];
        hinge.transform.scale = 3;
        require(document.editSelected(hinge, error), "Expected an unsaved change to the source branch");
        document.select(sourceRoot);
        const auto clipboard = document.copySelectedBranch();
        require(clipboard && clipboard->nodes.size() == 5 && clipboard->nodes.front().parent == -1 &&
                document.selected() == sourceRoot && document.dirty() && document.canUndo(),
                "Copy must capture only the authored branch without altering the source document");

        require(document.open(destination, error), "Expected to open the destination scene");
        const auto parent = nodeIndex(document, "Gallery", -1);
        document.select(parent);
        auto multipleRoots = *clipboard;
        multipleRoots.nodes[1].parent = -1;
        require(!document.pasteBranch(multipleRoots, error) && !error.empty() && !document.dirty() &&
                !document.canUndo() && document.selected() == parent && document.asset().nodes.size() == 3,
                "A clipboard branch with multiple roots must be rejected before insertion");
        require(document.pasteBranch(*clipboard, error), "Expected to paste into a different scene");
        const auto root = nodeIndex(document, "Display 2", static_cast<int>(parent));
        const auto& nodes = document.asset().nodes;
        require(document.selected() == root && root > nodeIndex(document, "Shelf", static_cast<int>(parent)) &&
                nodes.size() == 8 && document.dirty() && document.asset().validate(error),
                "Paste must select a uniquely named branch after the destination parent's existing children");
        require(at(nodes[root].transform.position, 9, -10) && nodes[root].transform.rotation == 70 &&
                nodes[root].transform.scale == -2 && !nodes[root].visible,
                "Pasting below another parent must preserve the branch's local transform and visibility");
        const auto front = nodeIndex(document, "Front", static_cast<int>(root));
        const auto lamp = nodeIndex(document, "Lamp", static_cast<int>(root));
        const auto map = nodeIndex(document, "Map", static_cast<int>(root));
        const auto& pastedHinge = nodes[nodeIndex(document, "Hinge", static_cast<int>(front))];
        require(front < lamp && lamp < map && at(pastedHinge.transform.position, 3, 2) &&
                pastedHinge.transform.scale == 3 && !pastedHinge.visible,
                "Paste must keep sibling draw order and the latest unsaved descendant transforms");
        require(nodes[front].sprite && nodes[front].sprite->texturePath == fs::canonical("scene-sprite.bmp") &&
                nodes[front].sprite->animation && nodes[front].sprite->animation->frameCount == 2 &&
                nodes[lamp].scenePath == fs::canonical(linked) &&
                nodes[map].tilemapPath == fs::canonical("tilemap project/maps/room map.tweny2map"),
                "Paste must retain sprite, linked scene, and tilemap references from the source directory");

        require(document.undo() && !document.dirty() && !document.canUndo() &&
                document.selected() == parent && document.asset().nodes.size() == 3,
                "One undo must remove the pasted branch and select the parent again");
        require(document.redo() && document.selected() == root && document.asset().nodes.size() == 8,
                "One redo must restore the pasted branch and its selection");
        require(document.save(destination, Tweny2::AssetSaveMode::Replace, error),
                "Expected to save the destination with the pasted branch");
        const auto saved = readText(destination);
        require(saved.find("\"../../workshop/light.tweny2scene\"") != std::string::npos &&
                saved.find("\"../../../scene-sprite.bmp\"") != std::string::npos &&
                saved.find("\"../../../tilemap project/maps/room map.tweny2map\"") != std::string::npos,
                "Saving must write pasted asset references relative to the destination");
        require(document.open(destination, error) && document.pasteBranch(*clipboard, error) &&
                document.selected() == nodeIndex(document, "Display", -1),
                "The clipboard must remain reusable, with names unique among destination siblings");

        require(document.open(linkedTarget, error), "Expected to open the branch's nested linked source");
        document.select(0);
        require(!document.pasteBranch(*clipboard, error) && !error.empty() && !document.dirty() &&
                !document.canUndo() && document.selected() == 0 && document.asset().nodes.size() == 1,
                "Pasting a branch that links back to the destination must leave the document and history intact");
    }

    void testSaveSceneBranch(SDL_Renderer* renderer) {
        const auto project = fs::path("branch export project");
        const auto source = project / "levels" / "rooftop.tweny2scene";
        const auto destination = project / "parts" / "fixtures" / "panel.tweny2scene";
        fs::create_directories(source.parent_path());
        fs::create_directories(destination.parent_path());
        fs::remove(destination);
        std::ofstream(source) << "TWENY2_SCENE 1\n"
            << "node -1 \"Rooftop\" 31 44 14 0.75 1\n"
            << "node 0 \"Panel\" 9 10 70 -2 0\n"
            << "node -1 \"Unrelated\" 0 0 0 1 1\n"
            << "sprite 1 \"Back\" 6 8 0 1 1 \"../../scene-sprite.bmp\" 0 0 0 0 4 4\n"
            << "node 2 \"Other child\" 0 0 0 1 1\n"
            << "sprite 1 \"Front\" 6 8 0 1 1 \"../../scene-sprite.bmp\" 0 0 4 0 4 4\n"
            << "node 3 \"Hinge\" 3 2 45 2 0\n"
            << "node 0 \"Sibling\" 0 0 0 1 1\n";

        Tweny2SceneEditor::SceneDocument document;
        std::string error;
        require(document.open(source, error), "Expected the original scene to open");
        require(!document.saveSelectedBranch(destination, error) && !fs::exists(destination),
                "Saving the branch without a selection must create no scene");
        const auto original = readText(source);
        document.select(6);
        auto hinge = document.asset().nodes[6];
        hinge.transform.scale = 3;
        require(document.editSelected(hinge, error), "Expected the first unsaved edit");
        hinge.transform.position.x = 30;
        require(document.editSelected(hinge, error) && document.undo(), "Expected an available redo before exporting");
        document.select(1);

        require(document.saveSelectedBranch(destination, error), "Expected to save the selected branch as a new scene");
        const auto exported = readText(destination);
        require(exported.find("\"../../../scene-sprite.bmp\"") != std::string::npos,
                "An exported sprite must refer to the texture relative to the branch scene");
        require(!document.saveSelectedBranch(destination, error) && readText(destination) == exported &&
                !document.saveSelectedBranch(source, error) && readText(source) == original,
                "Branch export must protect both the current scene and an existing destination");
        require(document.path() == fs::canonical(source) && document.selected() == 1 && document.dirty() &&
                document.canUndo() && document.canRedo() && document.asset().nodes.size() == 8 &&
                at(document.asset().nodes[1].transform.position, 9, 10),
                "Saving a branch must preserve the editing document and its history");
        require(document.redo() && at(document.asset().nodes[6].transform.position, 30, 2),
                "The prior redo must still apply after export");

        Tweny2SceneEditor::SceneDocument branch;
        require(branch.open(destination, error) && branch.asset().nodes.size() == 4,
                "The new scene must contain only the selected branch");
        const auto& root = branch.asset().nodes.front();
        require(root.name == "Panel" && root.parent == -1 && !root.visible && at(root.transform.position, 0, 0) &&
                root.transform.rotation == 0 && root.transform.scale == 1,
                "The exported root must be placed at the origin with an identity transform and its local visibility intact");
        const auto back = nodeIndex(branch, "Back", 0);
        const auto front = nodeIndex(branch, "Front", 0);
        const auto& exportedHinge = branch.asset().nodes[nodeIndex(branch, "Hinge", static_cast<int>(back))];
        require(back < front && !exportedHinge.visible && at(exportedHinge.transform.position, 3, 2) &&
                exportedHinge.transform.rotation == 45 && exportedHinge.transform.scale == 3,
                "Export must preserve sibling order, child transforms, and unsaved edits from the current revision");

        Tweny2::Scene2DAsset host;
        auto& link = host.nodes.emplace_back();
        link.name = "Linked panel";
        link.scenePath = destination;
        link.transform.position = {14, 12};
        Tweny2::AssetManager assets;
        auto scene = host.instantiate(assets, renderer, error);
        auto* instance = scene ? dynamic_cast<Tweny2::SceneInstance2D*>(scene->root().findChild("Linked panel")) : nullptr;
        auto* panel = instance && instance->content() ? instance->content()->findChild("Panel") : nullptr;
        require(panel != nullptr, "The exported branch must load as a scene instance");
        panel->setVisible(true);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        scene->render();
        require(pixelAt(renderer, 22, 22) == std::array<Uint8, 4>{0, 255, 0, 255},
                "The linked branch must resolve its texture and draw the original front sprite last");
        scene.reset();
        assets.clear();
    }

    void testSceneViewport() {
        Tweny2SceneEditor::SceneViewport view;
        const SDL_Rect canvas{260, 94, 640, 480};
        const SDL_FPoint point{150, 100};
        require(at(view.screenPosition(point, canvas), 442, 226), "Expected the original scene view at unit zoom");
        require(view.zoomAt({442, 226}, 1, canvas) && view.zoom() == 1.25f &&
                at(view.screenPosition(point, canvas), 442, 226), "Zoom must hold the world point under the cursor in place");
        view.pan(20, -30);
        require(at(view.screenPosition(point, canvas), 462, 196), "Panning must follow screen distance at any zoom");
        const auto world = view.worldPosition({462, 196}, canvas);
        require(world && at(*world, point.x, point.y) && !view.worldPosition({259, 196}, canvas),
                "Picking must invert pan and zoom only inside the canvas");
        require(view.frame({100, 200, 200, 100}, canvas) && at(view.screenPosition({200, 250}, canvas), 580, 334),
                "Framing must center the world bounds in the camera");
        const auto topLeft = view.screenPosition({100, 200}, canvas);
        const auto bottomRight = view.screenPosition({300, 300}, canvas);
        require(topLeft.x > canvas.x && topLeft.y > canvas.y && bottomRight.x < canvas.x + canvas.w &&
                bottomRight.y < canvas.y + canvas.h, "Framing should fit the bounds with padding");
        const auto previousZoom = view.zoom();
        require(view.center({500, 300}, canvas) && view.zoom() == previousZoom &&
                at(view.screenPosition({500, 300}, canvas), 580, 334), "Centering an empty node must retain zoom");
        view.reset();
        require(view.zoom() == 1.0f && at(view.offset(), -32, -32), "Reset must restore the original pan and zoom");
    }

    void testSceneGrid() {
        Tweny2SceneEditor::SceneViewport view;
        const SDL_Rect canvas{260, 94, 640, 480};
        const SDL_Point topLeft{canvas.x, canvas.y};

        auto lines = view.gridLines(24);
        require(lines && lines->firstX == 8.0 && lines->firstY == 8.0 && lines->step == 24.0,
                "The grid must align to world multiples at a negative viewport offset");
        view.pan(0, -37);
        require(view.zoomAt(topLeft, 1, canvas), "Expected to zoom around the viewport offset");
        lines = view.gridLines(24);
        require(lines && lines->firstX == 10.0 && lines->firstY == 23.75 && lines->step == 30.0,
                "The grid phase and spacing must follow pan and zoom");
        require(view.zoomAt(topLeft, -32, canvas), "Expected to reach minimum zoom");
        lines = view.gridLines(16);
        require(lines && lines->firstX == 4.0 && lines->firstY == 7.375 && lines->step == 8.0,
                "At minimum zoom, visible grid lines must stay aligned and at least eight pixels apart");
        require(!view.gridLines(0), "Expected the grid to reject nonpositive spacing");

        using Tweny2SceneEditor::snapGridDelta;
        const auto snapped = snapGridDelta({13.25f, -9.5f}, {5.5f, -4.0f}, 16);
        require(snapped && at(*snapped, 2.75f, -6.5f), "Snapping must align the moved world origin on both axes");
        const auto ties = snapGridDelta({12, -12}, {12, -12}, 16);
        require(ties && at(*ties, 20, -20), "Snapping halfway points must round away from the world origin");
        const auto still = snapGridDelta({13.25f, -9.5f}, {}, 16);
        require(still && at(*still, 0, 0), "An off-grid node must stay in place when the pointer has not moved");
        require(!snapGridDelta({2, 4}, {1, 1}, -1) &&
                !snapGridDelta({2, 4}, {std::numeric_limits<float>::infinity(), 1}, 16),
                "Snapping must reject invalid spacing and displacements");
    }

    void testSceneRotationDrag() {
        using Tweny2SceneEditor::SceneRotationDrag;
        using Tweny2SceneEditor::sceneRotationHit;
        const SDL_Rect canvas{200, 100, 400, 300};
        const SDL_FPoint pivot{300, 200};
        const SDL_Point right{344, 200};
        const SDL_Point down{300, 244};
        const SDL_Point left{256, 200};
        const SDL_Point up{300, 156};
        require(sceneRotationHit(pivot, right, canvas) && sceneRotationHit(pivot, {337, 200}, canvas) &&
                sceneRotationHit(pivot, {351, 200}, canvas) && !sceneRotationHit(pivot, {352, 200}, canvas) &&
                !sceneRotationHit(pivot, {300, 200}, canvas),
                "The rotation ring should be easy to grab and leave the pivot free");
        require(sceneRotationHit({207, 200}, {251, 200}, canvas) &&
                !sceneRotationHit({207, 200}, {163, 200}, canvas) &&
                !sceneRotationHit({199, 200}, {243, 200}, canvas),
                "Only the visible part of a ring around an on-canvas pivot is interactive");

        SceneRotationDrag clockwise(pivot, right, 7.0f);
        require(clockwise.rotation(true) == 7.0f, "Starting a snapped rotation should preserve the original angle");
        clockwise.move(down);
        require(clockwise.rotation(false) == 97.0f, "Downward movement from the right must rotate clockwise");
        for (const SDL_Point point : {left, up, right, down, left, up, right}) {
            clockwise.move(point);
        }
        require(clockwise.rotation(false) == 727.0f, "The rotation gesture must accumulate complete turns");

        SceneRotationDrag counterclockwise(pivot, right, 7.0f);
        counterclockwise.move({341, 185});
        const auto unsnapped = counterclockwise.rotation(false);
        require(counterclockwise.rotation(true) == -8.0f && unsnapped && *unsnapped < -13.0f,
                "Snapping must round the counterclockwise change relative to the original angle");
        counterclockwise.move(right);
        require(counterclockwise.rotation(false) == 7.0f, "Returning through a reversed arc should restore the angle");

        SceneRotationDrag acrossCut(pivot, {256, 205}, 0.0f);
        acrossCut.move({256, 195});
        require(acrossCut.rotation(true) == 15.0f, "Crossing the angle branch cut must continue the short clockwise arc");
        acrossCut.move({256, 205});
        require(acrossCut.rotation(false) == 0.0f, "Crossing back over the branch cut should reverse the same change");

        SceneRotationDrag throughPivot(pivot, right, 5.0f);
        throughPivot.move(down);
        throughPivot.move({300, 201});
        throughPivot.move(left);
        require(throughPivot.rotation(false) == 95.0f, "Passing near the pivot should resume from a fresh pointer angle");
        throughPivot.move(up);
        require(throughPivot.rotation(false) == 185.0f, "The gesture must still rotate after leaving the pivot");

        SceneRotationDrag invalid(pivot, right, std::numeric_limits<float>::quiet_NaN());
        require(!invalid.rotation(false) && !sceneRotationHit({pivot.x, std::numeric_limits<float>::infinity()}, right, canvas),
                "The rotation gesture must reject nonfinite angles and hit positions");
    }

    void testSceneScaleDrag() {
        using Tweny2SceneEditor::SceneScaleDrag;
        using Tweny2SceneEditor::sceneScaleHandle;
        using Tweny2SceneEditor::sceneScaleHit;
        const SDL_Rect canvas{200, 100, 400, 300};
        const SDL_FPoint pivot{300, 200};
        const auto right = sceneScaleHandle(pivot, canvas);
        const auto left = sceneScaleHandle({549, 200}, canvas);
        require(right && at(*right, 344, 200) && left && at(*left, 505, 200),
                "The grip should be 44 pixels from the pivot and flip left to fit the canvas");
        require(!sceneScaleHandle({300, 106}, canvas) && !sceneScaleHandle({199, 200}, canvas) &&
                !sceneScaleHandle({235, 200}, {200, 100, 70, 300}),
                "The grip and pivot must fit inside the canvas");
        require(sceneScaleHit(*right, {350, 206}) && !sceneScaleHit(*right, {353, 200}) &&
                !sceneScaleHit(*right, {300, 200}),
                "The square grip should be easy to grab and leave the pivot free");

        SceneScaleDrag grow(pivot, *right, {347, 198}, 1.25f);
        require(grow.scale(false) == 1.25f && grow.scale(true) == 1.25f,
                "Grabbing away from the center of the grip should preserve the original scale");
        grow.move({347, 350});
        require(grow.scale(false) == 1.25f, "Vertical pointer movement must leave the scale unchanged");
        grow.move({391, 200});
        require(grow.scale(false) == 2.5f, "Dragging the grip outward by 44 pixels must double the scale");
        grow.move({357, 200});
        const auto snapped = grow.scale(true);
        require(snapped && std::abs(*snapped - 1.55f) < 0.0001f,
                "Snap must round the scale change to a tenth relative to the original magnitude");
        grow.move({297, 200});
        require(grow.scale(false) == 0.0f, "Dragging through the pivot must clamp to zero");
        grow.move({347, 200});
        require(grow.scale(false) == 1.25f, "Extending the same drag must recover from the zero clamp");

        SceneScaleDrag negative({549, 200}, *left, {505, 200}, -2.0f);
        negative.move({461, 200});
        require(negative.scale(false) == -4.0f, "Dragging a left grip outward must increase the negative magnitude");
        negative.move({549, 200});
        const auto negativeZero = negative.scale(false);
        require(negativeZero && *negativeZero == 0.0f && std::signbit(*negativeZero),
                "Shrinking a negative scale to zero should preserve its sign");
        SceneScaleDrag regrow({549, 200}, *left, {505, 200}, *negativeZero);
        regrow.move({461, 200});
        require(regrow.scale(false) == -1.0f, "A new gesture must be able to restore a signed zero scale");

        SceneScaleDrag clamped(pivot, *right, {344, 200}, 0.13f);
        clamped.move({300, 200});
        require(clamped.scale(true) == 0.0f, "Reaching the pivot must clamp to zero while snapping");
        const SDL_FPoint fractionalPivot{470.03f, 200.5f};
        const auto fractionalHandle = sceneScaleHandle(fractionalPivot, canvas);
        require(fractionalHandle.has_value(), "The grip must support fractional viewport positions");
        SceneScaleDrag fractional(fractionalPivot, *fractionalHandle, {514, 201}, 1.0f);
        fractional.move({470, 201});
        require(fractional.scale(false) == 0.0f, "A 44-pixel drag must clamp at fractional viewport positions");

        SceneScaleDrag overflow(pivot, *right, {344, 200}, std::numeric_limits<float>::max());
        overflow.move({388, 200});
        require(!overflow.scale(false) &&
                !sceneScaleHandle({pivot.x, std::numeric_limits<float>::infinity()}, canvas),
                "Scale gestures must reject values outside the finite float range");
    }
}

int main() {
    SDL_SetMainReady();
    if (SDL_Init(0) != 0) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    int result = 0;
    try {
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
            SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        require(surface != nullptr, SDL_GetError());
        const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
            SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        require(renderer != nullptr, SDL_GetError());
        testHierarchy(renderer.get());
        testMutation(renderer.get());
        testSprite(renderer.get());
        testSceneAsset(renderer.get());
        testTilemapScene(renderer.get());
        testAnimatedScene(renderer.get());
        testLinkedScenes(renderer.get());
        testSceneHierarchyEdits();
        testSceneHierarchyCollapse();
        testSceneHierarchySearch();
        testDuplicateSceneBranch();
        testSceneBranchClipboard();
        testSaveSceneBranch(renderer.get());
        testSceneViewport();
        testSceneGrid();
        testSceneRotationDrag();
        testSceneScaleDrag();
    } catch (const std::exception& error) {
        std::cerr << "Scene test failed. " << error.what() << '\n';
        result = 1;
    }
    SDL_Quit();
    return result;
}
