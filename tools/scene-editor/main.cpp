#include "SceneDocument.h"
#include "ScenePlaytest.h"
#include "SceneView.h"
#include "SceneViewport.h"
#include "../editor/EditorDialog.h"
#include "../editor/EditorView.h"
#include "assets/AssetManager.h"
#include "core/SceneInstance2D.h"
#include "graphics/Tilemap.h"
#include "graphics/Tilemap2D.h"
#include "graphics/TilemapAsset.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {
    namespace fs = std::filesystem;
    using namespace Tweny2SceneEditor;
    using Tweny2Editor::EditorDialog;
    using Tweny2Editor::FileDialogFields;
    using Tweny2Editor::FileDialogMode;

    std::string numberText(float number) {
        std::ostringstream text;
        text.imbue(std::locale::classic());
        text << std::setprecision(std::numeric_limits<float>::max_digits10) << number;
        return text.str();
    }

    template<class Number>
    bool readNumber(const std::string& text, Number& value) {
        std::istringstream input(text);
        input.imbue(std::locale::classic());
        return (input >> value) && std::isfinite(value) && (input >> std::ws).eof();
    }

    bool readRegion(const std::string& text, std::optional<SDL_Rect>& value) {
        std::istringstream input(text);
        input.imbue(std::locale::classic());
        if ((input >> std::ws).eof()) {
            value.reset();
            return true;
        }
        SDL_Rect region;
        if (!(input >> region.x >> region.y >> region.w >> region.h) || !(input >> std::ws).eof()) {
            return false;
        }
        value = region;
        return true;
    }

    class SceneEditor {
    public:
        ~SceneEditor() {
            m_dialog.close();
            clearPreview();
        }

        bool initialize() {
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
            m_window.reset(SDL_CreateWindow("Tweny2 Scene Editor", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                           1200, 760, SDL_WINDOW_RESIZABLE));
            if (!m_window) {
                return false;
            }
            SDL_SetWindowMinimumSize(m_window.get(), 920, 600);
            m_renderer.reset(SDL_CreateRenderer(m_window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
            if (!m_renderer) {
                m_renderer.reset(SDL_CreateRenderer(m_window.get(), -1, SDL_RENDERER_SOFTWARE));
            }
            if (!m_renderer) {
                return false;
            }
            SDL_SetRenderDrawBlendMode(m_renderer.get(), SDL_BLENDMODE_BLEND);
            updateLayout();
            return true;
        }

        bool open(const fs::path& path) {
            std::string error;
            if (!m_document.open(path, error)) {
                m_status = std::move(error);
                return false;
            }
            clearPreview();
            m_viewport.reset();
            m_hierarchy.reset();
            m_firstRow = 0;
            closeSearch();
            refresh("Scene opened.");
            return true;
        }

        const std::string& status() const { return m_status; }

        void run() {
            m_previousFrameTick = SDL_GetPerformanceCounter();
            while (m_running) {
                updatePreview();
                render();
                SDL_Event event;
                if (SDL_WaitEventTimeout(&event, 16)) {
                    do {
                        handleEvent(event);
                    } while (m_running && SDL_PollEvent(&event));
                }
            }
        }

    private:
        struct PositionMove {
            Tweny2::Node2D* node;
            SDL_FPoint initial;
            SDL_FPoint worldOrigin;
            Tweny2::Transform2D parentInverse;
        };

        struct Drag {
            PositionMove move;
            SDL_Point start;
        };

        struct Nudge {
            PositionMove move;
            SDL_Keycode key;
            SDL_FPoint worldDelta{};
        };

        struct CanvasTransformDrag {
            Tweny2::Node2D* node;
            Tweny2::Transform2D initial;
            std::variant<SceneRotationDrag, SceneScaleDrag> gesture;
        };

        std::string_view searchQuery() const {
            return m_searchQuery ? std::string_view(*m_searchQuery) : std::string_view{};
        }

        void updateLayout(bool rebuildRows = false) {
            int width = 0;
            int height = 0;
            SDL_GetWindowSize(m_window.get(), &width, &height);
            m_layout = makeSceneLayout(width, height, m_searchQuery.has_value());
            if (m_searchFocused) {
                SDL_SetTextInputRect(&m_layout.searchBox);
            }
            revealSelection(rebuildRows);
        }

        std::size_t lastRowOffset() const {
            const auto visible = static_cast<std::size_t>(m_layout.visibleRows);
            return m_rows.size() > visible ? m_rows.size() - visible : 0;
        }

        void revealSelection(bool documentChanged = false) {
            const auto selection = m_document.selected();
            const auto query = searchQuery();
            const bool expanded = selection && query.empty() && !m_choosingParent &&
                                  m_hierarchy.reveal(m_document.asset(), *selection);
            if (documentChanged || expanded) {
                m_rows = m_hierarchy.rows(m_document.asset(), query);
            }
            m_firstRow = std::min(m_firstRow, lastRowOffset());
            if (!selection || m_layout.visibleRows == 0) {
                return;
            }
            const auto row = std::find_if(m_rows.begin(), m_rows.end(), [&](const SceneRow& item) {
                return item.node == *selection;
            });
            if (row != m_rows.end()) {
                const auto index = static_cast<std::size_t>(row - m_rows.begin());
                const auto visible = static_cast<std::size_t>(m_layout.visibleRows);
                if (index < m_firstRow) {
                    m_firstRow = index;
                } else if (index >= m_firstRow + visible) {
                    m_firstRow = index - visible + 1;
                }
            }
        }

        void focusSearch(bool selectAll) {
            if (!m_searchQuery) {
                m_searchQuery.emplace();
                updateLayout();
            }
            if (!m_searchFocused) {
                SDL_StartTextInput();
                m_searchFocused = true;
            }
            m_searchSelectAll = selectAll && !m_searchQuery->empty();
            SDL_SetTextInputRect(&m_layout.searchBox);
        }

        void blurSearch() {
            if (m_searchFocused) {
                SDL_StopTextInput();
                m_searchFocused = false;
                m_searchSelectAll = false;
            }
        }

        void closeSearch() {
            if (!m_searchQuery) {
                return;
            }
            blurSearch();
            m_searchQuery.reset();
            m_firstRow = 0;
            updateLayout(true);
        }

        void refreshSearchResults() {
            m_rows = m_hierarchy.rows(m_document.asset(), searchQuery());
            m_firstRow = 0;
        }

        void insertSearchText(std::string_view text) {
            text = text.substr(0, text.find_first_of("\r\n"));
            if (text.empty()) {
                return;
            }
            if (m_searchSelectAll) {
                m_searchQuery->clear();
                m_searchSelectAll = false;
            }
            m_searchQuery->append(text);
            refreshSearchResults();
        }

        void eraseSearchText(bool backward) {
            auto& query = *m_searchQuery;
            if (m_searchSelectAll) {
                query.clear();
                m_searchSelectAll = false;
            } else if (backward && !query.empty()) {
                auto end = query.size();
                do {
                    --end;
                } while (end > 0 && (static_cast<unsigned char>(query[end]) & 0xC0) == 0x80);
                query.resize(end);
            } else {
                return;
            }
            refreshSearchResults();
        }

        void searchKeyDown(const SDL_KeyboardEvent& key, bool shortcut) {
            if (shortcut) {
                switch (key.keysym.sym) {
                    case SDLK_a: m_searchSelectAll = !m_searchQuery->empty(); break;
                    case SDLK_c:
                    case SDLK_x:
                        if (m_searchSelectAll && SDL_SetClipboardText(m_searchQuery->c_str()) == 0 &&
                            key.keysym.sym == SDLK_x) {
                            eraseSearchText(false);
                        }
                        break;
                    case SDLK_v: {
                        const std::unique_ptr<char, decltype(&SDL_free)> clipboard(SDL_GetClipboardText(), SDL_free);
                        if (clipboard) {
                            insertSearchText(clipboard.get());
                        }
                        break;
                    }
                    default: break;
                }
                return;
            }

            switch (key.keysym.sym) {
                case SDLK_BACKSPACE: eraseSearchText(true); break;
                case SDLK_DELETE: eraseSearchText(false); break;
                case SDLK_TAB: blurSearch(); break;
                case SDLK_RETURN: case SDLK_KP_ENTER:
                    if (key.repeat == 0) {
                        blurSearch();
                        const auto match = std::find_if(m_rows.begin(), m_rows.end(), [](const SceneRow& row) {
                            return row.matchesSearch;
                        });
                        if (match != m_rows.end() && !m_choosingParent) {
                            selectHierarchyNode(match->node);
                            revealSelection();
                        }
                    }
                    break;
                default: break;
            }
        }

        void refresh(std::string status) {
            m_status = std::move(status);
            revealSelection(true);
            std::string error;
            m_preview = m_document.asset().instantiate(m_assets, m_renderer.get(), error, m_document.path());
            if (!m_preview) {
                m_status = "Preview unavailable. " + error;
                auto layoutOnly = m_document.asset();
                for (auto& node : layoutOnly.nodes) {
                    node.sprite.reset();
                    node.tilemapPath.reset();
                    node.scenePath.reset();
                }
                m_preview = layoutOnly.instantiate(m_assets, m_renderer.get(), error);
            }
        }

        void clearPreview() {
            m_playtest.reset();
            m_preview.reset();
            m_assets.clear();
        }

        void reloadAssets() {
            Tweny2::AssetManager assets;
            std::string error;
            auto preview = m_document.asset().instantiate(assets, m_renderer.get(), error, m_document.path());
            if (preview) {
                clearPreview();
                m_assets = std::move(assets);
                m_preview = std::move(preview);
                m_status = "Scene assets reloaded.";
            } else {
                assets.clear();
                m_status = "Could not reload scene assets. " + error;
            }
        }

        Tweny2::Node2D* previewSelection() const {
            const auto selection = m_document.selected();
            if (!m_preview || !selection) {
                return nullptr;
            }
            const auto& nodes = m_document.asset().nodes;
            std::vector<std::size_t> path;
            for (auto index = *selection;;) {
                path.push_back(index);
                const int parent = nodes[index].parent;
                if (parent < 0) {
                    break;
                }
                index = static_cast<std::size_t>(parent);
            }
            auto* node = &m_preview->root();
            for (auto it = path.rbegin(); it != path.rend() && node; ++it) {
                node = node->findChild(nodes[*it].name);
            }
            return node;
        }

        std::optional<std::size_t> editableIndex(const Tweny2::Node2D& hit) const {
            std::vector<std::string_view> path;
            for (auto* node = &hit; node->parent(); node = node->parent()) {
                const auto* instance = dynamic_cast<const Tweny2::SceneInstance2D*>(node->parent());
                if (instance && instance->content() == node) {
                    // The linked source is edited in its own document.
                    path.clear();
                } else {
                    path.push_back(node->name());
                }
            }

            const auto& nodes = m_document.asset().nodes;
            int parent = -1;
            for (std::size_t index = 0; index < nodes.size() && !path.empty(); ++index) {
                if (nodes[index].parent == parent && nodes[index].name == path.back()) {
                    parent = static_cast<int>(index);
                    path.pop_back();
                }
            }
            if (path.empty() && parent >= 0) {
                return static_cast<std::size_t>(parent);
            }
            return std::nullopt;
        }

        SDL_FPoint screenPosition(const Tweny2::Node2D& node) const {
            return m_viewport.screenPosition(node.worldTransform().position, m_layout.canvas);
        }

        std::optional<SDL_FPoint> anchor() const {
            if (const auto* node = previewSelection()) {
                const auto pos = screenPosition(*node);
                if (std::isfinite(pos.x) && std::isfinite(pos.y)) {
                    return pos;
                }
            }
            return std::nullopt;
        }

        void frameSelection() {
            finishPendingTransforms();
            if (!m_preview) {
                return;
            }
            const auto* selected = previewSelection();
            const auto& target = selected ? *selected : m_preview->root();
            const auto bounds = target.worldBounds();
            if (bounds && m_viewport.frame(*bounds, m_layout.canvas)) {
                m_status = selected ? "Framed " + selected->name() + "." : "Scene framed.";
            } else if (selected && m_viewport.center(selected->worldTransform().position, m_layout.canvas)) {
                m_status = "Centered on " + selected->name() + ".";
            } else {
                m_status = "No visible scene content to frame.";
            }
        }

        void render() const {
            auto* renderer = m_renderer.get();
            SDL_SetRenderDrawColor(renderer, 17, 24, 33, 255);
            SDL_RenderClear(renderer);
            SDL_RenderSetViewport(renderer, &m_layout.canvas);
            SDL_SetRenderDrawColor(renderer, 25, 34, 46, 255);
            SDL_RenderFillRect(renderer, nullptr);
            if (m_grid.visible && !m_playtest) {
                if (const auto grid = m_viewport.gridLines(m_grid.spacing)) {
                    drawSceneGrid(renderer, {m_layout.canvas.w, m_layout.canvas.h}, *grid);
                }
            }
            if (m_preview) {
                m_preview->setViewOffset(m_playtest ? m_playtest->viewOffset(m_layout.canvas) : m_viewport.offset());
                m_preview->setViewScale(m_playtest ? 1.0f : m_viewport.zoom());
                m_preview->render();
            }
            if (m_playtest) {
                m_playtest->draw(renderer, m_layout.canvas);
            }
            SDL_RenderSetViewport(renderer, nullptr);
            const auto mode = m_playtest ? SceneViewMode::Playing :
                              m_choosingParent ? SceneViewMode::ChoosingParent : SceneViewMode::Editing;
            const auto search = m_searchQuery
                ? std::optional{SceneSearchView{searchQuery(), m_searchFocused, m_searchSelectAll}} : std::nullopt;
            SceneTransformView transformView{m_transformTool, std::nullopt};
            if (m_transformDrag) {
                const auto& transform = m_transformDrag->node->localTransform();
                transformView.previewValue = m_transformTool == SceneTransformTool::Rotate
                    ? transform.rotation : transform.scale;
            }
            drawSceneEditor(renderer, m_layout, m_document, m_rows, m_firstRow,
                            m_playtest ? std::nullopt : anchor(), mode, m_animationsPaused, m_viewport.zoom(),
                            m_grid, m_copiedBranch.has_value(), search, transformView, m_status);
            m_dialog.draw(renderer, m_layout.width, m_layout.height);
            SDL_RenderPresent(renderer);
        }

        bool confirm(const char* title, const std::string& message, const char* action) const {
            const SDL_MessageBoxButtonData buttons[] = {
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Cancel"},
                {0, 1, action},
            };
            const SDL_MessageBoxData prompt{SDL_MESSAGEBOX_WARNING, m_window.get(), title, message.c_str(),
                                             2, buttons, nullptr};
            int answer = 0;
            return SDL_ShowMessageBox(&prompt, &answer) == 0 && answer == 1;
        }

        bool canLeave() const {
            return !m_document.dirty() || confirm("Unsaved scene", "Discard the unsaved changes to this scene?", "Discard");
        }

        void openSaveAs() {
            FileDialogFields fields;
            const auto& path = m_document.path();
            fields.mapPath = path.empty() ? "scene.tweny2scene" : path.u8string();
            m_dialog.open(FileDialogMode::SaveSceneAs, fields);
        }

        void saveScene() {
            if (m_document.path().empty()) {
                openSaveAs();
                return;
            }
            std::string error;
            m_status = m_document.save(m_document.path(), Tweny2::AssetSaveMode::Replace, error) ?
                       "Scene saved." : std::move(error);
        }

        void saveAs(fs::path path) {
            if (path.empty()) {
                m_dialog.setError("Enter a scene filename.");
                return;
            }
            if (!path.has_extension()) {
                path += ".tweny2scene";
            }
            const auto destination = fs::symlink_status(path);
            auto mode = Tweny2::AssetSaveMode::CreateNew;
            if (fs::exists(destination)) {
                if (!confirm("Replace scene", "Replace '" + path.u8string() + "'?", "Replace")) {
                    return;
                }
                mode = Tweny2::AssetSaveMode::Replace;
            }
            std::string error;
            if (m_document.save(path, mode, error)) {
                m_status = "Scene saved.";
                m_dialog.close();
            } else {
                m_dialog.setError(std::move(error));
            }
        }

        void openSaveBranch() {
            if (!m_document.selected()) {
                m_status = "Select a node in the hierarchy to save a branch.";
                return;
            }
            FileDialogFields fields;
            fields.mapPath = (m_document.path().parent_path() / "branch.tweny2scene").u8string();
            m_dialog.open(FileDialogMode::SaveSceneBranch, fields);
        }

        void saveBranch(fs::path path) {
            const auto filename = path.filename();
            if (filename.empty() || filename == "." || filename == "..") {
                m_dialog.setError("Enter a filename for the branch scene.");
                return;
            }
            if (!path.has_extension()) {
                path += ".tweny2scene";
            }
            const auto destination = m_document.path().parent_path() / path;
            std::string error;
            if (m_document.saveSelectedBranch(destination, error)) {
                m_status = "Branch saved as " + destination.filename().u8string() + ".";
                m_dialog.close();
            } else {
                m_dialog.setError(std::move(error));
            }
        }

        const Tweny2::Scene2DNodeData* selection() const {
            const auto index = m_document.selected();
            return index ? &m_document.asset().nodes[*index] : nullptr;
        }

        void openTransform() {
            const auto* node = selection();
            if (!node) {
                return;
            }
            FileDialogFields fields;
            fields.sceneName = node->name;
            fields.sceneX = numberText(node->transform.position.x);
            fields.sceneY = numberText(node->transform.position.y);
            fields.sceneRotation = numberText(node->transform.rotation);
            fields.sceneScale = numberText(node->transform.scale);
            m_dialog.open(FileDialogMode::SceneTransform, fields);
        }

        void openSprite(bool adding) {
            FileDialogFields fields;
            if (!adding) {
                const auto* node = selection();
                if (!node || !node->sprite) {
                    return;
                }
                const auto& sprite = *node->sprite;
                fields.tilesetPath = sprite.texturePath.u8string();
                fields.spriteOriginX = numberText(sprite.origin.x);
                fields.spriteOriginY = numberText(sprite.origin.y);
                if (sprite.region) {
                    const auto& region = *sprite.region;
                    fields.spriteRegion = std::to_string(region.x) + " " + std::to_string(region.y) + " " +
                                          std::to_string(region.w) + " " + std::to_string(region.h);
                }
                if (sprite.animation) {
                    fields.spriteFrameCount = std::to_string(sprite.animation->frameCount);
                    fields.spriteFrameTime = numberText(sprite.animation->secondsPerFrame);
                }
            }
            m_addingAsset = adding;
            m_dialog.open(FileDialogMode::SceneSprite, fields);
        }

        void openTilemap(bool adding) {
            FileDialogFields fields;
            if (!adding) {
                const auto* node = selection();
                if (!node || !node->tilemapPath) {
                    return;
                }
                fields.mapPath = node->tilemapPath->u8string();
            }
            m_addingAsset = adding;
            m_dialog.open(FileDialogMode::SceneTilemap, fields);
        }

        void openSceneLink(bool adding) {
            FileDialogFields fields;
            if (!adding) {
                const auto* node = selection();
                if (!node || !node->scenePath) {
                    return;
                }
                fields.mapPath = node->scenePath->u8string();
            }
            m_addingAsset = adding;
            m_dialog.open(FileDialogMode::SceneLink, fields);
        }

        void submitTransform(const FileDialogFields& fields) {
            auto node = *selection();
            node.name = fields.sceneName;
            auto& transform = node.transform;
            if (!readNumber(fields.sceneX, transform.position.x) || !readNumber(fields.sceneY, transform.position.y) ||
                !readNumber(fields.sceneRotation, transform.rotation) || !readNumber(fields.sceneScale, transform.scale)) {
                m_dialog.setError("Enter finite numbers for position, rotation, and scale.");
                return;
            }
            std::string error;
            if (m_document.editSelected(std::move(node), error)) {
                m_dialog.close();
                refresh("Transform updated.");
            } else {
                m_dialog.setError(std::move(error));
            }
        }

        void submitSprite(const FileDialogFields& fields) {
            Tweny2::Scene2DSpriteData sprite;
            if (fields.tilesetPath.empty() || !readNumber(fields.spriteOriginX, sprite.origin.x) ||
                !readNumber(fields.spriteOriginY, sprite.origin.y) || !readRegion(fields.spriteRegion, sprite.region)) {
                m_dialog.setError("Enter a texture path, numeric origin, and four atlas integers or a blank region.");
                return;
            }
            if (!fields.spriteFrameCount.empty() || !fields.spriteFrameTime.empty()) {
                Tweny2::SpriteAnimationData animation;
                if (!sprite.region || !readNumber(fields.spriteFrameCount, animation.frameCount) ||
                    animation.frameCount < 2 || !readNumber(fields.spriteFrameTime, animation.secondsPerFrame) ||
                    animation.secondsPerFrame <= 0.0f) {
                    m_dialog.setError("Enter a first-frame region, at least two frames, and positive seconds per frame.");
                    return;
                }
                sprite.animation = animation;
            }
            const auto base = m_document.path().empty() ? fs::current_path() : m_document.path().parent_path();
            sprite.texturePath = fs::weakly_canonical(base / fs::u8path(fields.tilesetPath));
            auto node = m_addingAsset ? Tweny2::Scene2DNodeData{} : *selection();
            node.sprite = std::move(sprite);
            std::string error;
            if (node.sprite->animation) {
                auto standalone = node;
                standalone.parent = -1;
                if (standalone.name.empty()) {
                    standalone.name = "Sprite";
                }
                const Tweny2::Scene2DAsset candidate{{std::move(standalone)}};
                if (!candidate.instantiate(m_assets, m_renderer.get(), error)) {
                    m_dialog.setError(std::move(error));
                    return;
                }
            }
            if (applyAsset(std::move(node), m_addingAsset, error)) {
                m_dialog.close();
                refresh(m_addingAsset ? "Sprite added." : "Sprite updated.");
            } else {
                m_dialog.setError(std::move(error));
            }
        }

        bool applyAsset(Tweny2::Scene2DNodeData node, bool adding, std::string& error) {
            return adding ? m_document.addNode(std::move(node), error) : m_document.editSelected(std::move(node), error);
        }

        bool setTilemap(const fs::path& path, bool adding, std::string& error) {
            if (path.empty()) {
                error = "Choose an existing .tweny2map file.";
                return false;
            }
            const auto base = m_document.path().empty() ? fs::current_path() : m_document.path().parent_path();
            auto node = adding ? Tweny2::Scene2DNodeData{} : *selection();
            node.tilemapPath = fs::weakly_canonical(base / path);
            Tweny2::Tilemap map;
            if (!map.loadAsset(*node.tilemapPath, m_assets, m_renderer.get(), error) ||
                !applyAsset(std::move(node), adding, error)) {
                return false;
            }
            refresh(adding ? "Tilemap added." : "Tilemap updated.");
            return true;
        }

        void submitSceneLink(const fs::path& path) {
            if (path.empty()) {
                m_dialog.setError("Choose a .tweny2scene file to link.");
                return;
            }
            const auto base = m_document.path().empty() ? fs::current_path() : m_document.path().parent_path();
            auto node = m_addingAsset ? Tweny2::Scene2DNodeData{} : *selection();
            node.scenePath = fs::weakly_canonical(base / path);
            std::string error;
            if (applyAsset(std::move(node), m_addingAsset, error)) {
                m_dialog.close();
                refresh(m_addingAsset ? "Linked scene added." : "Scene link updated.");
            } else {
                m_dialog.setError(std::move(error));
            }
        }

        void submitDialog() {
            const auto& fields = m_dialog.fields();
            switch (m_dialog.mode()) {
                case FileDialogMode::OpenScene:
                    if (canLeave()) {
                        if (open(fs::u8path(fields.mapPath))) {
                            m_dialog.close();
                        } else {
                            m_dialog.setError(m_status);
                        }
                    }
                    break;
                case FileDialogMode::SaveSceneAs: saveAs(fs::u8path(fields.mapPath)); break;
                case FileDialogMode::SaveSceneBranch: saveBranch(fs::u8path(fields.mapPath)); break;
                case FileDialogMode::SceneTransform: submitTransform(fields); break;
                case FileDialogMode::SceneSprite: submitSprite(fields); break;
                case FileDialogMode::SceneLink: submitSceneLink(fs::u8path(fields.mapPath)); break;
                case FileDialogMode::SceneTilemap: {
                    std::string error;
                    if (setTilemap(fs::u8path(fields.mapPath), m_addingAsset, error)) {
                        m_dialog.close();
                    } else {
                        m_dialog.setError(std::move(error));
                    }
                    break;
                }
                default: break;
            }
        }

        void toggleParentPicker() {
            if (m_choosingParent) {
                m_choosingParent = false;
                revealSelection();
                m_status = "Parent selection canceled.";
            } else if (m_document.selected()) {
                m_choosingParent = true;
                m_status = "Click the new parent or Scene root. Press Esc to cancel.";
            }
        }

        void toggleHierarchyBranch(std::size_t node) {
            const auto& asset = m_document.asset();
            const bool collapsed = m_hierarchy.toggle(asset, node);
            m_rows = m_hierarchy.rows(asset);
            m_firstRow = std::min(m_firstRow, lastRowOffset());

            const auto selection = m_document.selected();
            if (collapsed && selection && !m_choosingParent &&
                std::none_of(m_rows.begin(), m_rows.end(), [&](const SceneRow& row) { return row.node == *selection; })) {
                m_document.select(node);
            }
        }

        void selectHierarchyNode(std::optional<std::size_t> index) {
            if (!m_choosingParent) {
                m_document.select(index);
                return;
            }

            std::string error;
            if (m_document.reparentSelected(index, error)) {
                m_choosingParent = false;
                refresh("Parent updated.");
            } else {
                m_status = std::move(error);
            }
        }

        void togglePlaytest() {
            if (m_playtest) {
                m_playtest.reset();
                m_status = "Playtest stopped.";
                return;
            }
            const auto* node = selection();
            if (!node || !node->tilemapPath) {
                m_status = "Select a tilemap in the hierarchy to playtest.";
                return;
            }
            const auto* map = dynamic_cast<const Tweny2::Tilemap2D*>(previewSelection());
            if (!map) {
                m_status = "The selected tilemap is unavailable in the preview.";
                return;
            }

            ScenePlaytest preview;
            std::string error;
            if (!preview.start(*map, error)) {
                m_status = std::move(error);
                return;
            }
            m_playtest = std::move(preview);
            m_previousFrameTick = SDL_GetPerformanceCounter();
            m_status = "Playtesting " + node->name;
        }

        void updatePreview() {
            const auto now = SDL_GetPerformanceCounter();
            const auto elapsed = static_cast<double>(now - m_previousFrameTick) / SDL_GetPerformanceFrequency();
            m_previousFrameTick = now;
            const auto deltaTime = static_cast<float>(std::min(elapsed, 0.1));
            if (m_playtest) {
                const auto movement = Tweny2Editor::playtestMovement(m_window.get());
                m_playtest->step(movement.x, movement.y, deltaTime);
            }
            if (m_preview && (m_playtest || !m_animationsPaused)) {
                m_preview->update(deltaTime);
            }
        }

        void handlePlaytestEvent(const SDL_Event& event) {
            if (event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
                (event.key.keysym.sym == SDLK_ESCAPE || event.key.keysym.sym == SDLK_F5)) {
                togglePlaytest();
            } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
                       sceneActionAt({event.button.x, event.button.y}, m_layout) == SceneAction::Play) {
                togglePlaytest();
            }
        }

        void action(SceneAction action) {
            finishPendingTransforms();
            if (m_choosingParent && action != SceneAction::Reparent && action != SceneAction::Find) {
                return;
            }
            switch (action) {
                case SceneAction::New:
                    if (canLeave()) {
                        m_document.newScene();
                        clearPreview();
                        m_viewport.reset();
                        m_hierarchy.reset();
                        closeSearch();
                        refresh("New scene.");
                    }
                    break;
                case SceneAction::Open: m_dialog.open(FileDialogMode::OpenScene); break;
                case SceneAction::Find:
                    if (m_searchQuery) {
                        closeSearch();
                    } else {
                        focusSearch(false);
                    }
                    break;
                case SceneAction::Save: saveScene(); break;
                case SceneAction::SaveAs: openSaveAs(); break;
                case SceneAction::SaveBranch: openSaveBranch(); break;
                case SceneAction::CopyBranch:
                    if (auto branch = m_document.copySelectedBranch()) {
                        m_copiedBranch = std::move(branch);
                        m_status = "Branch copied.";
                    } else {
                        m_status = "Select a node to copy its branch.";
                    }
                    break;
                case SceneAction::PasteBranch: {
                    if (!m_copiedBranch) {
                        m_status = "Copy a branch before pasting.";
                        break;
                    }
                    std::string error;
                    if (m_document.pasteBranch(*m_copiedBranch, error)) {
                        refresh("Branch pasted.");
                    } else {
                        m_status = std::move(error);
                    }
                    break;
                }
                case SceneAction::ToggleGrid: m_grid.visible = !m_grid.visible; break;
                case SceneAction::ToggleSnap: m_grid.snapping = !m_grid.snapping; break;
                case SceneAction::GridSpacing: {
                    constexpr std::array spacings{8, 16, 24, 32, 48, 64};
                    const auto next = std::upper_bound(spacings.begin(), spacings.end(), m_grid.spacing);
                    m_grid.spacing = next == spacings.end() ? spacings.front() : *next;
                    break;
                }
                case SceneAction::DuplicateBranch: {
                    std::string error;
                    if (m_document.duplicateSelected(error)) {
                        refresh("Branch duplicated.");
                    } else {
                        m_status = std::move(error);
                    }
                    break;
                }
                case SceneAction::Undo: if (m_document.undo()) { refresh("Undid last edit."); } break;
                case SceneAction::Redo: if (m_document.redo()) { refresh("Redid last edit."); } break;
                case SceneAction::AddNode: {
                    std::string error;
                    if (m_document.addNode({}, error)) {
                        refresh("Node added.");
                    } else {
                        m_status = std::move(error);
                    }
                    break;
                }
                case SceneAction::AddSprite: openSprite(true); break;
                case SceneAction::AddTilemap: openTilemap(true); break;
                case SceneAction::AddScene: openSceneLink(true); break;
                case SceneAction::Remove: if (m_document.removeSelected()) { refresh("Node removed."); } break;
                case SceneAction::MoveEarlier:
                case SceneAction::MoveLater:
                    if (m_document.moveSelectedSibling(action == SceneAction::MoveLater)) {
                        refresh("Sibling order updated.");
                    }
                    break;
                case SceneAction::Reparent: toggleParentPicker(); break;
                case SceneAction::Play: togglePlaytest(); break;
                case SceneAction::Transform: openTransform(); break;
                case SceneAction::Rotate:
                case SceneAction::Scale:
                    if (m_document.selected()) {
                        const auto tool = action == SceneAction::Rotate ? SceneTransformTool::Rotate : SceneTransformTool::Scale;
                        m_transformTool = m_transformTool == tool ? SceneTransformTool::Move : tool;
                    }
                    break;
                case SceneAction::EditAsset:
                    if (const auto* node = selection(); node && node->scenePath) {
                        openSceneLink(false);
                    } else if (node && node->tilemapPath) {
                        openTilemap(false);
                    } else {
                        openSprite(false);
                    }
                    break;
                case SceneAction::ToggleVisible:
                    if (const auto* selected = selection()) {
                        auto node = *selected;
                        node.visible = !node.visible;
                        std::string error;
                        if (m_document.editSelected(std::move(node), error)) {
                            refresh("Visibility changed.");
                        } else {
                            m_status = std::move(error);
                        }
                    }
                    break;
                case SceneAction::Count: break;
            }
        }

        void selectCanvasNode(SDL_Point point) {
            if (auto* node = previewSelection()) {
                const auto pos = screenPosition(*node);
                const auto& canvas = m_layout.canvas;
                const auto initial = node->localTransform();
                if (m_transformTool == SceneTransformTool::Rotate && sceneRotationHit(pos, point, canvas)) {
                    m_transformDrag = CanvasTransformDrag{node, initial, SceneRotationDrag{pos, point, initial.rotation}};
                    return;
                }
                if (m_transformTool == SceneTransformTool::Scale) {
                    const auto handle = sceneScaleHandle(pos, canvas);
                    if (handle && sceneScaleHit(*handle, point)) {
                        m_transformDrag = CanvasTransformDrag{node, initial, SceneScaleDrag{pos, *handle, point, initial.scale}};
                        return;
                    }
                }
                if (pos.x >= canvas.x && pos.x < canvas.x + canvas.w &&
                    pos.y >= canvas.y && pos.y < canvas.y + canvas.h &&
                    std::abs(point.x - pos.x) <= 10 && std::abs(point.y - pos.y) <= 10) {
                    startDrag(point, *node);
                    return;
                }
            }

            const auto world = m_viewport.worldPosition(point, m_layout.canvas);
            const auto* hit = m_preview && world ? m_preview->root().pick(*world) : nullptr;
            const auto selected = hit ? editableIndex(*hit) : std::nullopt;
            m_document.select(selected);
            if (selected && !searchQuery().empty() &&
                std::none_of(m_rows.begin(), m_rows.end(), [&](const SceneRow& row) { return row.node == *selected; })) {
                closeSearch();
            }
            revealSelection();
            if (auto* node = previewSelection()) {
                startDrag(point, *node);
            }
        }

        std::optional<PositionMove> startPositionMove(Tweny2::Node2D& node) {
            const auto parent = node.parent()->worldTransform();
            if (parent.scale == 0.0f || !std::isfinite(parent.scale) || !std::isfinite(parent.rotation)) {
                m_status = "Change the parent's transform before moving this node.";
                return std::nullopt;
            }
            const float inverseScale = 1.0f / parent.scale;
            if (!std::isfinite(inverseScale)) {
                m_status = "The parent's scale is too small to move this node.";
                return std::nullopt;
            }
            const auto initial = node.localTransform().position;
            return PositionMove{&node, initial, parent.transformPoint(initial), {{}, -parent.rotation, inverseScale}};
        }

        void startDrag(SDL_Point point, Tweny2::Node2D& node) {
            if (const auto move = startPositionMove(node)) {
                m_drag = Drag{*move, point};
            }
        }

        void movePosition(const PositionMove& move, SDL_FPoint worldDelta) {
            const auto delta = move.parentInverse.transformPoint(worldDelta);
            const SDL_FPoint position{move.initial.x + delta.x, move.initial.y + delta.y};
            if (std::isfinite(position.x) && std::isfinite(position.y)) {
                move.node->localTransform().position = position;
            }
        }

        void moveDrag(const SDL_MouseMotionEvent& motion) {
            if (m_panning) {
                m_viewport.pan(static_cast<float>(motion.xrel), static_cast<float>(motion.yrel));
            } else if (m_transformDrag) {
                const SDL_Point pointer{motion.x, motion.y};
                std::visit([pointer](auto& gesture) { gesture.move(pointer); }, m_transformDrag->gesture);
                previewCanvasTransform((SDL_GetModState() & KMOD_SHIFT) != 0);
            } else if (m_drag) {
                const auto& drag = *m_drag;
                const auto zoom = m_viewport.zoom();
                SDL_FPoint worldDelta{static_cast<float>((static_cast<double>(motion.x) - drag.start.x) / zoom),
                                      static_cast<float>((static_cast<double>(motion.y) - drag.start.y) / zoom)};
                if (m_grid.snapping) {
                    const auto snapped = snapGridDelta(drag.move.worldOrigin, worldDelta, m_grid.spacing);
                    if (!snapped) {
                        return;
                    }
                    worldDelta = *snapped;
                }
                movePosition(drag.move, worldDelta);
            }
        }

        void previewCanvasTransform(bool snap) {
            if (!m_transformDrag) {
                return;
            }
            auto& transform = m_transformDrag->node->localTransform();
            if (const auto* rotation = std::get_if<SceneRotationDrag>(&m_transformDrag->gesture)) {
                if (const auto angle = rotation->rotation(snap)) {
                    transform.rotation = *angle;
                }
            } else if (const auto scale = std::get<SceneScaleDrag>(m_transformDrag->gesture).scale(snap)) {
                transform.scale = *scale;
            }
        }

        void finishCanvasTransform(bool commit) {
            if (!m_transformDrag) {
                return;
            }
            const auto edit = *m_transformDrag;
            m_transformDrag.reset();
            auto& transform = edit.node->localTransform();
            if (commit && (transform.rotation != edit.initial.rotation || transform.scale != edit.initial.scale)) {
                auto node = *selection();
                node.transform = transform;
                std::string error;
                if (m_document.editSelected(std::move(node), error)) {
                    m_status = "Transform updated.";
                    return;
                }
                m_status = std::move(error);
            }
            transform = edit.initial;
        }

        bool handleNudge(const SDL_KeyboardEvent& key, float distance) {
            const auto code = key.keysym.sym;
            SDL_FPoint step;
            switch (code) {
                case SDLK_LEFT: step = {-distance, 0}; break;
                case SDLK_RIGHT: step = {distance, 0}; break;
                case SDLK_UP: step = {0, -distance}; break;
                case SDLK_DOWN: step = {0, distance}; break;
                default: return false;
            }
            if (m_drag || m_transformDrag || m_panning) {
                return true;
            }
            if (key.repeat == 0) {
                finishNudge(true);
                if (auto* node = previewSelection()) {
                    if (const auto move = startPositionMove(*node)) {
                        m_nudge = Nudge{*move, code};
                    }
                }
            }
            if (m_nudge && m_nudge->key == code) {
                auto& nudge = *m_nudge;
                nudge.worldDelta.x += step.x;
                nudge.worldDelta.y += step.y;
                movePosition(nudge.move, nudge.worldDelta);
            }
            return true;
        }

        bool finishPositionMove(const PositionMove& move, bool commit) {
            const auto position = move.node->localTransform().position;
            if (commit && (position.x != move.initial.x || position.y != move.initial.y)) {
                auto node = *selection();
                node.transform.position = position;
                std::string error;
                if (m_document.editSelected(std::move(node), error)) {
                    return true;
                }
                m_status = std::move(error);
            }
            move.node->localTransform().position = move.initial;
            return false;
        }

        void finishDrag(bool commit) {
            m_panning = false;
            if (!m_drag) {
                return;
            }
            const auto move = m_drag->move;
            m_drag.reset();
            if (finishPositionMove(move, commit)) {
                refresh("Node moved.");
            }
        }

        void finishNudge(bool commit) {
            if (!m_nudge) {
                return;
            }
            const auto move = m_nudge->move;
            m_nudge.reset();
            if (finishPositionMove(move, commit)) {
                // The live preview already has the new position. Keep its animation and hierarchy scroll.
                m_status = "Node moved.";
            }
        }

        void finishPendingTransforms() {
            finishCanvasTransform(false);
            finishDrag(false);
            finishNudge(true);
        }

        void mouseDown(const SDL_MouseButtonEvent& button) {
            const SDL_Point point{button.x, button.y};
            if (button.button == SDL_BUTTON_MIDDLE && SDL_PointInRect(&point, &m_layout.canvas)) {
                finishPendingTransforms();
                blurSearch();
                m_panning = true;
                return;
            }
            if (button.button != SDL_BUTTON_LEFT || m_panning) {
                return;
            }
            finishPendingTransforms();
            if (m_searchQuery && SDL_PointInRect(&point, &m_layout.searchBox)) {
                focusSearch(false);
                return;
            }
            blurSearch();
            if (const auto item = sceneActionAt(point, m_layout)) {
                action(*item);
            } else if (SDL_PointInRect(&point, &m_layout.rootRow)) {
                selectHierarchyNode(std::nullopt);
            } else if (SDL_PointInRect(&point, &m_layout.rows)) {
                const auto offset = static_cast<std::size_t>((point.y - m_layout.rows.y) / m_layout.rowHeight);
                const auto index = m_firstRow + offset;
                if (index < m_rows.size()) {
                    const auto row = m_rows[index];
                    if (sceneDisclosureAt(point, m_layout, offset, row, !searchQuery().empty())) {
                        toggleHierarchyBranch(row.node);
                    } else {
                        selectHierarchyNode(row.node);
                    }
                }
            } else if (!m_choosingParent && SDL_PointInRect(&point, &m_layout.canvas)) {
                selectCanvasNode(point);
            }
        }

        void mouseWheel(const SDL_MouseWheelEvent& wheel) {
#if SDL_VERSION_ATLEAST(2, 26, 0)
            const SDL_Point pointer{wheel.mouseX, wheel.mouseY};
#else
            SDL_Point pointer;
            SDL_GetMouseState(&pointer.x, &pointer.y);
#endif
            const int direction = wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
            if (SDL_PointInRect(&pointer, &m_layout.hierarchy)) {
                const int amount = std::clamp(wheel.y, -16, 16) * direction;
                if (amount > 0) {
                    m_firstRow -= std::min(m_firstRow, static_cast<std::size_t>(amount));
                } else {
                    m_firstRow += std::min(lastRowOffset() - m_firstRow, static_cast<std::size_t>(-amount));
                }
            } else if (!m_drag && !m_transformDrag && !m_panning && !m_choosingParent &&
                       SDL_PointInRect(&pointer, &m_layout.canvas)) {
                float steps = static_cast<float>(wheel.y);
#if SDL_VERSION_ATLEAST(2, 0, 18)
                if (wheel.preciseY != 0.0f) {
                    steps = wheel.preciseY;
                }
#endif
                m_viewport.zoomAt(pointer, steps * direction, m_layout.canvas);
            }
        }

        void keyDown(const SDL_KeyboardEvent& key) {
            const auto code = key.keysym.sym;
            const bool shortcut = (key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0;
            const bool alt = (key.keysym.mod & KMOD_ALT) != 0;
            const bool shift = (key.keysym.mod & KMOD_SHIFT) != 0;
            if (code == SDLK_LSHIFT || code == SDLK_RSHIFT) {
                previewCanvasTransform(shift);
            }
            if (key.repeat == 0 && shortcut && code == SDLK_f) {
                finishPendingTransforms();
                focusSearch(true);
                return;
            }
            if (key.repeat == 0 && code == SDLK_ESCAPE && m_searchQuery &&
                !m_drag && !m_transformDrag && !m_nudge && !m_panning) {
                closeSearch();
                return;
            }
            if (m_searchFocused) {
                searchKeyDown(key, shortcut);
                return;
            }
            if (key.repeat == 0 && !shortcut && alt) {
                switch (code) {
                    case SDLK_UP: action(SceneAction::MoveEarlier); break;
                    case SDLK_DOWN: action(SceneAction::MoveLater); break;
                    case SDLK_p: action(SceneAction::Reparent); break;
                    default: break;
                }
                return;
            }
            if (m_choosingParent) {
                if (key.repeat == 0 && code == SDLK_ESCAPE) {
                    toggleParentPicker();
                }
                return;
            }
            if (!shortcut && !alt && handleNudge(key, shift ? static_cast<float>(m_grid.spacing) : 1.0f)) {
                return;
            }
            if (key.repeat == 0 && shortcut) {
                switch (code) {
                    case SDLK_n: action(SceneAction::New); break;
                    case SDLK_o: action(SceneAction::Open); break;
                    case SDLK_s: action(shift ? SceneAction::SaveAs : SceneAction::Save); break;
                    case SDLK_e: action(SceneAction::SaveBranch); break;
                    case SDLK_d: action(SceneAction::DuplicateBranch); break;
                    case SDLK_c: action(SceneAction::CopyBranch); break;
                    case SDLK_v: action(SceneAction::PasteBranch); break;
                    case SDLK_m: action(SceneAction::AddTilemap); break;
                    case SDLK_i: action(SceneAction::AddScene); break;
                    case SDLK_z: action(shift ? SceneAction::Redo : SceneAction::Undo); break;
                    case SDLK_y: action(SceneAction::Redo); break;
                    default: break;
                }
            } else if (!shortcut && key.repeat == 0) {
                switch (code) {
                    case SDLK_DELETE: action(SceneAction::Remove); break;
                    case SDLK_HOME: finishPendingTransforms(); m_viewport.reset(); break;
                    case SDLK_f: frameSelection(); break;
                    case SDLK_g: action(SceneAction::ToggleGrid); break;
                    case SDLK_s: action(SceneAction::ToggleSnap); break;
                    case SDLK_e: action(SceneAction::Rotate); break;
                    case SDLK_t: action(SceneAction::Scale); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: action(SceneAction::EditAsset); break;
                    case SDLK_r: finishPendingTransforms(); reloadAssets(); break;
                    case SDLK_F5: action(SceneAction::Play); break;
                    case SDLK_SPACE:
                        m_animationsPaused = !m_animationsPaused;
                        m_status = m_animationsPaused ? "Animation preview paused." : "Animation preview resumed.";
                        break;
                    case SDLK_ESCAPE:
                        if (m_nudge) {
                            finishNudge(false);
                        } else if (m_transformDrag) {
                            finishCanvasTransform(false);
                        } else if (m_drag || m_panning) {
                            finishDrag(false);
                        } else if (m_transformTool != SceneTransformTool::Move) {
                            m_transformTool = SceneTransformTool::Move;
                        } else {
                            requestClose();
                        }
                        break;
                    default: break;
                }
            }
        }

        void requestClose() {
            finishPendingTransforms();
            if (canLeave()) {
                m_running = false;
            }
        }

        void handleEvent(const SDL_Event& event) {
            std::unique_ptr<char, decltype(&SDL_free)> dropped(event.type == SDL_DROPFILE ? event.drop.file : nullptr, SDL_free);
            if (event.type == SDL_QUIT || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE)) {
                requestClose();
                return;
            }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                updateLayout();
            }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                finishPendingTransforms();
                blurSearch();
            }
            if (m_playtest) {
                handlePlaytestEvent(event);
                return;
            }
            try {
                if (m_dialog.active()) {
                    const auto result = m_dialog.handleEvent(event, m_layout.width, m_layout.height);
                    if (result == EditorDialog::Result::Submit) {
                        submitDialog();
                    } else if (result == EditorDialog::Result::Cancel) {
                        m_dialog.close();
                    }
                    return;
                }
                switch (event.type) {
                    case SDL_KEYDOWN: keyDown(event.key); break;
                    case SDL_TEXTINPUT:
                        if (m_searchFocused) {
                            insertSearchText(event.text.text);
                        }
                        break;
                    case SDL_KEYUP:
                        if (event.key.keysym.sym == SDLK_LSHIFT || event.key.keysym.sym == SDLK_RSHIFT) {
                            previewCanvasTransform((event.key.keysym.mod & KMOD_SHIFT) != 0);
                        }
                        if (m_nudge && m_nudge->key == event.key.keysym.sym) {
                            finishNudge(true);
                        }
                        break;
                    case SDL_MOUSEBUTTONDOWN: mouseDown(event.button); break;
                    case SDL_MOUSEBUTTONUP:
                        if (event.button.button == SDL_BUTTON_LEFT) {
                            if (m_transformDrag) {
                                finishCanvasTransform(true);
                            } else if (m_drag) {
                                finishDrag(true);
                            }
                        }
                        if (event.button.button == SDL_BUTTON_MIDDLE) { m_panning = false; }
                        break;
                    case SDL_MOUSEMOTION: moveDrag(event.motion); break;
                    case SDL_MOUSEWHEEL: mouseWheel(event.wheel); break;
                    case SDL_DROPFILE:
                        finishPendingTransforms();
                        if (dropped && !m_choosingParent) {
                            const auto path = fs::u8path(dropped.get());
                            if (Tweny2::isTilemapAssetPath(path)) {
                                std::string error;
                                if (!setTilemap(fs::absolute(path), true, error)) {
                                    m_status = std::move(error);
                                }
                            } else if (canLeave()) {
                                open(path);
                            }
                        }
                        break;
                    default: break;
                }
            } catch (const fs::filesystem_error& error) {
                if (m_dialog.active()) {
                    m_dialog.setError(error.what());
                } else {
                    m_status = error.what();
                }
            }
        }

        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> m_window{nullptr, SDL_DestroyWindow};
        std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> m_renderer{nullptr, SDL_DestroyRenderer};
        Tweny2::AssetManager m_assets;
        std::unique_ptr<Tweny2::Scene2D> m_preview;
        SceneDocument m_document;
        std::optional<Tweny2::Scene2DAsset> m_copiedBranch;
        EditorDialog m_dialog;
        SceneLayout m_layout{};
        SceneHierarchy m_hierarchy;
        std::optional<std::string> m_searchQuery;
        std::vector<SceneRow> m_rows;
        std::size_t m_firstRow = 0;
        std::optional<Drag> m_drag;
        std::optional<CanvasTransformDrag> m_transformDrag;
        std::optional<Nudge> m_nudge;
        std::optional<ScenePlaytest> m_playtest;
        Uint64 m_previousFrameTick = 0;
        SceneViewport m_viewport;
        SceneGridSettings m_grid;
        std::string m_status;
        bool m_addingAsset = false;
        bool m_choosingParent = false;
        bool m_panning = false;
        SceneTransformTool m_transformTool = SceneTransformTool::Move;
        bool m_searchFocused = false;
        bool m_searchSelectAll = false;
        bool m_animationsPaused = false;
        bool m_running = true;
    };

    int runEditor(int argc, char** argv) {
        SceneEditor editor;
        if (!editor.initialize()) {
            std::cerr << "Could not open the scene editor. " << SDL_GetError() << '\n';
            return 1;
        }
        if (argc == 2 && !editor.open(fs::u8path(argv[1]))) {
            std::cerr << editor.status() << '\n';
            return 1;
        }
        editor.run();
        return 0;
    }
}

int main(int argc, char** argv) {
    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << "Usage: Tweny2SceneEditor [file.tweny2scene]\n";
        return argc > 2 ? 1 : 0;
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "Could not start SDL. " << SDL_GetError() << '\n';
        return 1;
    }
    int result = 1;
    try {
        result = runEditor(argc, argv);
    } catch (const fs::filesystem_error& error) {
        std::cerr << error.what() << '\n';
    }
    SDL_Quit();
    return result;
}
