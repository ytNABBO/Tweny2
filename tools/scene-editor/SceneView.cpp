#include "SceneView.h"
#include "SceneDocument.h"
#include "SceneViewport.h"
#include "../editor/EditorView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace Tweny2SceneEditor {
    namespace {
        constexpr int MARGIN = 16;
        constexpr int GUTTER = 12;
        constexpr int WORKSPACE_Y = 94;
        constexpr int FOOTER_HEIGHT = 56;
        constexpr int HIERARCHY_WIDTH = 232;
        constexpr int INSPECTOR_WIDTH = 248;
        constexpr int INSET = 12;
        constexpr int HANDLE_RADIUS = 8;
        constexpr int HIERARCHY_BUTTON_HEIGHT = 28;

        constexpr SDL_Color PANEL{23, 33, 47, 255};
        constexpr SDL_Color CONTROL{31, 44, 60, 255};
        constexpr SDL_Color BORDER{51, 69, 89, 255};
        constexpr SDL_Color TEXT{235, 243, 251, 255};
        constexpr SDL_Color MUTED{154, 174, 195, 255};
        constexpr SDL_Color ACCENT{119, 227, 207, 255};
        constexpr SDL_Color SELECTION{35, 65, 69, 255};
        constexpr SDL_Color SPRITE{255, 195, 121, 255};
        constexpr SDL_Color TILEMAP{165, 190, 255, 255};
        constexpr SDL_Color LINKED_SCENE{218, 172, 247, 255};
        constexpr SDL_Color WORKSPACE{13, 20, 29, 255};
        constexpr SDL_Color GRID{36, 48, 63, 255};

        using Tweny2Editor::Ui::drawButton;
        using Tweny2Editor::Ui::drawText;
        using Tweny2Editor::Ui::fill;
        using Tweny2Editor::Ui::outline;

        std::size_t buttonIndex(SceneAction action) {
            return static_cast<std::size_t>(action);
        }

        const SDL_Rect& button(const SceneLayout& layout, SceneAction action) {
            return layout.buttons[buttonIndex(action)];
        }

        SDL_Rect hierarchyRow(const SceneLayout& layout, std::size_t offset) {
            return {layout.rows.x, layout.rows.y + static_cast<int>(offset) * layout.rowHeight,
                    layout.rows.w, layout.rowHeight - 2};
        }

        int hierarchyIconX(const SDL_Rect& item, const SceneRow& row) {
            return item.x + 11 * std::min(row.depth + 1, 9);
        }

        SDL_Rect hierarchyDisclosure(const SDL_Rect& item, const SceneRow& row) {
            constexpr int width = 10;
            return {hierarchyIconX(item, row) - width, item.y, width, item.h};
        }

        void drawDisclosure(SDL_Renderer* renderer, const SDL_Rect& rect, bool collapsed, SDL_Color color) {
            const int x = rect.x + rect.w / 2;
            const int y = rect.y + rect.h / 2;
            const SDL_Point right[]{{x - 2, y - 3}, {x + 1, y}, {x - 2, y + 3}};
            const SDL_Point down[]{{x - 3, y - 2}, {x, y + 1}, {x + 3, y - 2}};
            SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
            SDL_RenderDrawLines(renderer, collapsed ? right : down, 3);
        }

        void drawSearchBox(SDL_Renderer* renderer, const SDL_Rect& box, const SceneSearchView& search) {
            constexpr int padding = 10;
            constexpr int textScale = 2;
            constexpr int textAdvance = 6 * textScale;
            const int x = box.x + padding;
            const int y = box.y + (box.h - 7 * textScale) / 2;
            const int width = box.w - 2 * padding;
            const auto capacity = static_cast<std::size_t>(std::max(0, width - 1) / textAdvance);
            auto query = search.query;
            if (search.focused && query.size() > capacity) {
                query.remove_prefix(query.size() - capacity);
                while (!query.empty() && (static_cast<unsigned char>(query.front()) & 0xC0) == 0x80) {
                    query.remove_prefix(1);
                }
            }

            fill(renderer, box, WORKSPACE);
            outline(renderer, box, search.focused ? ACCENT : BORDER);
            const int textEnd = x + static_cast<int>(std::min(query.size(), capacity)) * textAdvance;
            if (search.focused && search.selectAll && !query.empty()) {
                fill(renderer, {x, box.y + 5, textEnd - x, box.h - 10}, SELECTION);
            }
            drawText(renderer, search.query.empty() ? "Find nodes" : query,
                     x, y, textScale, search.query.empty() ? MUTED : TEXT, width);
            if (search.focused && (!search.selectAll || query.empty())) {
                fill(renderer, {textEnd - 1, box.y + 6, 2, box.h - 12}, ACCENT);
            }
        }

        void drawToolbar(SDL_Renderer* renderer, const SceneLayout& layout, const SceneDocument& document,
                         SceneViewMode mode) {
            fill(renderer, {0, 0, layout.width, WORKSPACE_Y - 9}, PANEL);
            drawText(renderer, "TWENY2", MARGIN, 17, 2, ACCENT, 72);
            drawText(renderer, "SCENE EDITOR", 101, 17, 2, TEXT, 146);
            fill(renderer, {259, 13, 1, 21}, BORDER);
            auto title = document.path().empty() ? "Untitled scene" : document.path().filename().u8string();
            if (document.dirty()) {
                title += " *";
            }
            drawText(renderer, title, 275, 17, 2, document.dirty() ? SPRITE : MUTED, layout.width - 291);
            const bool enabled = mode == SceneViewMode::Editing;
            drawButton(renderer, button(layout, SceneAction::New), "NEW", enabled);
            drawButton(renderer, button(layout, SceneAction::Open), "OPEN", enabled);
            drawButton(renderer, button(layout, SceneAction::Save), "SAVE", enabled, document.dirty());
            drawButton(renderer, button(layout, SceneAction::SaveAs), "SAVE AS", enabled);
            drawButton(renderer, button(layout, SceneAction::Undo), "UNDO", enabled && document.canUndo());
            drawButton(renderer, button(layout, SceneAction::Redo), "REDO", enabled && document.canRedo());
            drawButton(renderer, button(layout, SceneAction::AddTilemap), "+ MAP", enabled);
            const auto selected = document.selected();
            const bool mapSelected = selected && document.asset().nodes[*selected].tilemapPath.has_value();
            const bool playing = mode == SceneViewMode::Playing;
            drawButton(renderer, button(layout, SceneAction::Play), playing ? "STOP" : "PLAY",
                       playing || (enabled && mapSelected), playing);
            drawButton(renderer, button(layout, SceneAction::AddScene), "+ SCENE", enabled);
            drawButton(renderer, button(layout, SceneAction::SaveBranch), "SAVE BRANCH", enabled && selected.has_value());
        }

        void drawHierarchy(SDL_Renderer* renderer, const SceneLayout& layout, const SceneDocument& document,
                           const std::vector<SceneRow>& rows, std::size_t firstRow, SceneViewMode mode,
                           bool hasCopiedBranch, std::optional<SceneSearchView> search) {
            const auto& panel = layout.hierarchy;
            const bool enabled = mode == SceneViewMode::Editing;
            const bool choosingParent = mode == SceneViewMode::ChoosingParent;
            const bool filtering = search && !search->query.empty();
            fill(renderer, panel, PANEL);
            outline(renderer, panel, choosingParent ? ACCENT : BORDER);
            drawText(renderer, "HIERARCHY", panel.x + INSET, panel.y + 13, 2, TEXT, panel.w - 2 * INSET);
            drawButton(renderer, button(layout, SceneAction::Find), "FIND",
                       mode != SceneViewMode::Playing, search.has_value());
            drawButton(renderer, button(layout, SceneAction::AddNode), "+ NODE", enabled);
            drawButton(renderer, button(layout, SceneAction::AddSprite), "+ SPRITE", enabled);
            drawButton(renderer, button(layout, SceneAction::Remove), "-",
                       enabled && document.selected().has_value());
            drawButton(renderer, button(layout, SceneAction::CopyBranch), "COPY",
                       enabled && document.selected().has_value());
            drawButton(renderer, button(layout, SceneAction::PasteBranch), "PASTE", enabled && hasCopiedBranch);
            drawButton(renderer, button(layout, SceneAction::DuplicateBranch), "DUPLICATE BRANCH",
                       enabled && document.selected().has_value());
            drawButton(renderer, button(layout, SceneAction::MoveEarlier), "UP",
                       enabled && document.canMoveSelectedSibling(false));
            drawButton(renderer, button(layout, SceneAction::MoveLater), "DOWN",
                       enabled && document.canMoveSelectedSibling(true));
            drawButton(renderer, button(layout, SceneAction::Reparent), choosingParent ? "CANCEL" : "PARENT",
                       choosingParent || (enabled && document.selected().has_value()), choosingParent);

            if (search) {
                drawSearchBox(renderer, layout.searchBox, *search);
            }
            const bool rootSelected = !document.selected();
            fill(renderer, layout.rootRow, rootSelected ? SELECTION : CONTROL);
            outline(renderer, layout.rootRow, rootSelected ? ACCENT : BORDER);
            const int rootX = layout.rootRow.x;
            const int rootY = layout.rootRow.y;
            outline(renderer, {rootX + 8, rootY + 8, 10, 10}, rootSelected ? ACCENT : MUTED);
            fill(renderer, {rootX + 11, rootY + 11, 4, 4}, rootSelected ? ACCENT : MUTED);
            drawText(renderer, "Scene root", rootX + 26, rootY + 6, 2,
                     rootSelected ? ACCENT : TEXT, layout.rootRow.w - 34);

            if (filtering && rows.empty() && layout.visibleRows > 0) {
                drawText(renderer, "No matches", layout.rows.x + 6, layout.rows.y + 4, 2,
                         MUTED, layout.rows.w - 12);
            }
            const auto start = std::min(firstRow, rows.size());
            const auto shown = std::min(rows.size() - start, static_cast<std::size_t>(layout.visibleRows));
            for (std::size_t offset = 0; offset < shown; ++offset) {
                const auto& row = rows[start + offset];
                const auto& node = document.asset().nodes[row.node];
                const bool selected = document.selected() == row.node;
                const bool muted = !node.visible || (filtering && !row.matchesSearch);
                const auto item = hierarchyRow(layout, offset);
                fill(renderer, item, selected ? SELECTION : CONTROL);
                if (selected) {
                    fill(renderer, {item.x, item.y, 3, item.h}, ACCENT);
                }
                const int iconX = hierarchyIconX(item, row);
                const SDL_Color icon = muted ? MUTED : node.scenePath ? LINKED_SCENE :
                                       node.tilemapPath ? TILEMAP : node.sprite ? SPRITE : ACCENT;
                if (row.hasChildren && !filtering) {
                    drawDisclosure(renderer, hierarchyDisclosure(item, row), row.collapsed, selected ? ACCENT : MUTED);
                } else {
                    fill(renderer, {iconX - 6, item.y + 10, 4, 1}, BORDER);
                }
                if (node.scenePath) {
                    outline(renderer, {iconX + 2, item.y + 6, 6, 6}, icon);
                    outline(renderer, {iconX, item.y + 8, 6, 6}, icon);
                } else if (node.tilemapPath) {
                    for (int y : {0, 4}) {
                        for (int x : {0, 4}) {
                            fill(renderer, {iconX + x, item.y + 7 + y, 3, 3}, icon);
                        }
                    }
                } else if (node.sprite) {
                    fill(renderer, {iconX, item.y + 7, 7, 7}, icon);
                } else {
                    outline(renderer, {iconX, item.y + 7, 7, 7}, icon);
                }
                const int textX = iconX + 14;
                drawText(renderer, node.name, textX, item.y + 4, 2,
                         muted ? MUTED : selected ? ACCENT : TEXT, item.x + item.w - textX - 7);
            }

            if (layout.visibleRows > 0 && rows.size() > static_cast<std::size_t>(layout.visibleRows)) {
                const SDL_Rect track{layout.rows.x + layout.rows.w + 4, layout.rows.y, 3, layout.rows.h};
                const auto visible = static_cast<std::size_t>(layout.visibleRows);
                const auto maximumOffset = rows.size() - visible;
                const int thumbHeight = std::max(10, static_cast<int>(track.h * (static_cast<double>(visible) / rows.size())));
                const double position = static_cast<double>(std::min(start, maximumOffset)) / maximumOffset;
                const int thumbY = track.y + static_cast<int>(position * (track.h - thumbHeight));
                fill(renderer, track, BORDER);
                fill(renderer, {track.x, thumbY, track.w, thumbHeight}, MUTED);
            }
        }

        std::string number(float value) {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::setprecision(6) << value;
            return stream.str();
        }

        std::string coordinates(SDL_FPoint point) {
            return number(point.x) + ", " + number(point.y);
        }

        void drawProperty(SDL_Renderer* renderer, int x, int y, int width, std::string_view label,
                          std::string_view value) {
            drawText(renderer, label, x, y, 1, MUTED, width);
            drawText(renderer, value, x, y + 13, 2, TEXT, width);
        }

        void drawInspector(SDL_Renderer* renderer, const SceneLayout& layout, const SceneDocument& document,
                           bool enabled, const SceneTransformView& transformView) {
            const auto& panel = layout.inspector;
            fill(renderer, panel, PANEL);
            outline(renderer, panel, BORDER);
            const int x = panel.x + INSET;
            const int width = panel.w - 2 * INSET;
            const auto& scaleButton = button(layout, SceneAction::Scale);
            drawText(renderer, "INSPECTOR", x, panel.y + 16, 1, TEXT, scaleButton.x - x);
            fill(renderer, {x, panel.y + 35, width, 1}, BORDER);
            const auto selected = document.selected();
            const bool toolsEnabled = enabled && selected.has_value();
            drawButton(renderer, scaleButton, "SCALE",
                       toolsEnabled, toolsEnabled && transformView.tool == SceneTransformTool::Scale);
            drawButton(renderer, button(layout, SceneAction::Rotate), "ROTATE",
                       toolsEnabled, toolsEnabled && transformView.tool == SceneTransformTool::Rotate);
            if (!selected) {
                drawText(renderer, "Select a node", x, panel.y + 53, 2, MUTED, width);
                return;
            }

            const auto& node = document.asset().nodes[*selected];
            const auto& transform = node.transform;
            const float rotation = transformView.tool == SceneTransformTool::Rotate
                ? transformView.previewValue.value_or(transform.rotation) : transform.rotation;
            const float scale = transformView.tool == SceneTransformTool::Scale
                ? transformView.previewValue.value_or(transform.scale) : transform.scale;
            drawText(renderer, node.scenePath ? "LINKED SCENE" : node.tilemapPath ? "TILEMAP" : node.sprite ? "SPRITE" : "NODE",
                     x, panel.y + 47, 1, node.scenePath ? LINKED_SCENE : node.tilemapPath ? TILEMAP : node.sprite ? SPRITE : ACCENT,
                     width);
            drawText(renderer, node.name, x, panel.y + 63, 2, TEXT, width);
            drawButton(renderer, button(layout, SceneAction::Transform), "EDIT TRANSFORM", enabled);

            drawProperty(renderer, x, panel.y + 146, width, "LOCAL POSITION X, Y", coordinates(transform.position));
            drawProperty(renderer, x, panel.y + 184, width / 2, "ROTATION (DEG)", number(rotation));
            drawProperty(renderer, x + width / 2, panel.y + 184, width / 2, "SCALE", number(scale));

            drawText(renderer, node.visible ? "Visible" : "Hidden", x, panel.y + 235, 2, TEXT, width - 94);
            drawButton(renderer, button(layout, SceneAction::ToggleVisible), node.visible ? "HIDE" : "SHOW", enabled);
            if (!node.sprite && !node.tilemapPath && !node.scenePath) {
                return;
            }

            fill(renderer, {x, panel.y + 271, width, 1}, BORDER);
            if (node.scenePath) {
                drawButton(renderer, button(layout, SceneAction::EditAsset), "EDIT SCENE", enabled);
                drawProperty(renderer, x, panel.y + 330, width, "SOURCE SCENE", node.scenePath->filename().u8string());
                return;
            }
            if (node.tilemapPath) {
                drawButton(renderer, button(layout, SceneAction::EditAsset), "EDIT MAP", enabled);
                drawProperty(renderer, x, panel.y + 330, width, "MAP FILE", node.tilemapPath->filename().u8string());
                return;
            }
            drawButton(renderer, button(layout, SceneAction::EditAsset), "EDIT SPRITE", enabled);
            const auto& sprite = *node.sprite;
            drawProperty(renderer, x, panel.y + 330, width, "TEXTURE", sprite.texturePath.filename().u8string());
            if (sprite.animation) {
                const auto& loop = *sprite.animation;
                drawProperty(renderer, x, panel.y + 368, width / 2, "PIVOT X, Y", coordinates(sprite.origin));
                drawProperty(renderer, x + width / 2, panel.y + 368, width / 2, "FRAMES / SEC EACH",
                             std::to_string(loop.frameCount) + " / " + number(loop.secondsPerFrame));
            } else {
                drawProperty(renderer, x, panel.y + 368, width, "PIVOT X, Y", coordinates(sprite.origin));
            }
            const auto region = sprite.region;
            const auto regionText = region ? std::to_string(region->x) + ", " + std::to_string(region->y) + " / " +
                                            std::to_string(region->w) + " x " + std::to_string(region->h) : "Full image";
            drawProperty(renderer, x, panel.y + 406, width, sprite.animation ? "FIRST FRAME" : "REGION", regionText);
        }

        bool canvasContainsAnchor(const SDL_Rect& canvas, SDL_FPoint anchor) {
            return std::isfinite(anchor.x) && std::isfinite(anchor.y) &&
                   anchor.x >= canvas.x && anchor.x < canvas.x + canvas.w &&
                   anchor.y >= canvas.y && anchor.y < canvas.y + canvas.h;
        }

        void drawRotationRing(SDL_Renderer* renderer, SDL_FPoint anchor) {
            static const auto offsets = [] {
                constexpr std::size_t segments = 64;
                constexpr double turn = 6.283185307179586;
                std::array<SDL_FPoint, segments + 1> points{};
                for (std::size_t segment = 0; segment < segments; ++segment) {
                    const double angle = turn * segment / segments;
                    points[segment] = {static_cast<float>(std::cos(angle) * SCENE_ROTATION_RADIUS),
                                       static_cast<float>(std::sin(angle) * SCENE_ROTATION_RADIUS)};
                }
                points.back() = points.front();
                return points;
            }();
            auto points = offsets;
            for (auto& point : points) {
                point.x += anchor.x;
                point.y += anchor.y;
            }
            SDL_SetRenderDrawColor(renderer, ACCENT.r, ACCENT.g, ACCENT.b, ACCENT.a);
            SDL_RenderDrawLinesF(renderer, points.data(), static_cast<int>(points.size()));
        }

        void drawScaleHandle(SDL_Renderer* renderer, SDL_FPoint anchor, SDL_FPoint position) {
            const int x = static_cast<int>(std::lround(position.x));
            const int y = static_cast<int>(std::lround(position.y));
            constexpr int radius = SCENE_SCALE_HANDLE_RADIUS;
            const SDL_Rect handle{x - radius, y - radius, 2 * radius + 1, 2 * radius + 1};
            SDL_SetRenderDrawColor(renderer, ACCENT.r, ACCENT.g, ACCENT.b, ACCENT.a);
            SDL_RenderDrawLineF(renderer, anchor.x, anchor.y, position.x, position.y);
            fill(renderer, handle, WORKSPACE);
            outline(renderer, handle, ACCENT);
            fill(renderer, {x - 2, y - 2, 5, 5}, ACCENT);
        }

        void drawCanvasHandles(SDL_Renderer* renderer, const SDL_Rect& canvas, SDL_FPoint anchor,
                               SceneTransformTool tool) {
            const int x = static_cast<int>(std::lround(anchor.x));
            const int y = static_cast<int>(std::lround(anchor.y));
            SDL_Rect inset{canvas.x + 1, canvas.y + 1, std::max(0, canvas.w - 2), std::max(0, canvas.h - 2)};
            SDL_RenderSetClipRect(renderer, &inset);
            if (tool == SceneTransformTool::Rotate) {
                drawRotationRing(renderer, anchor);
            } else if (tool == SceneTransformTool::Scale) {
                if (const auto handle = sceneScaleHandle(anchor, canvas)) {
                    drawScaleHandle(renderer, anchor, *handle);
                }
            }
            const SDL_Rect handle{x - HANDLE_RADIUS, y - HANDLE_RADIUS, 2 * HANDLE_RADIUS + 1, 2 * HANDLE_RADIUS + 1};
            fill(renderer, handle, WORKSPACE);
            outline(renderer, handle, ACCENT);
            fill(renderer, {x - 4, y, 9, 1}, ACCENT);
            fill(renderer, {x, y - 4, 1, 9}, ACCENT);
            SDL_RenderSetClipRect(renderer, nullptr);
        }

        void drawFooter(SDL_Renderer* renderer, const SceneLayout& layout, std::string_view status,
                        SceneViewMode mode, bool animationsPaused, float zoom, const SceneGridSettings& grid,
                        SceneTransformTool tool) {
            const int y = layout.height - FOOTER_HEIGHT + 10;
            fill(renderer, {0, y, layout.width, FOOTER_HEIGHT - 10}, PANEL);
            fill(renderer, {0, y, layout.width, 1}, BORDER);
            const bool playing = mode == SceneViewMode::Playing;
            const auto& gridButton = button(layout, SceneAction::ToggleGrid);
            const int statusRight = playing ? layout.width : gridButton.x;
            drawText(renderer, status, MARGIN, y + 7, 2, TEXT, statusRight - 2 * MARGIN);
            if (playing) {
                drawText(renderer, "WASD or arrows to move   Esc or F5 to stop", MARGIN, y + 28, 2,
                         MUTED, layout.width - 2 * MARGIN);
                return;
            }
            const bool enabled = mode == SceneViewMode::Editing;
            drawButton(renderer, gridButton, "GRID", enabled, grid.visible);
            drawButton(renderer, button(layout, SceneAction::GridSpacing), std::to_string(grid.spacing) + " PX", enabled);
            drawButton(renderer, button(layout, SceneAction::ToggleSnap), "SNAP", enabled, grid.snapping);

            const auto zoomLabel = std::to_string(std::lround(zoom * 100.0f)) + "%";
            const int labelWidth = Tweny2Editor::Ui::textWidth(zoomLabel, 2);
            const int labelX = layout.width - MARGIN - labelWidth;
            auto hint = animationsPaused ? "Wheel zoom   Middle drag pan   F frame   Home reset   Space resume" :
                                           "Wheel zoom   Middle drag pan   F frame   Home reset   Space pause";
            switch (tool) {
                case SceneTransformTool::Move: break;
                case SceneTransformTool::Rotate:
                    hint = "Drag ring to rotate   Shift snaps by 15 degrees   Esc cancels";
                    break;
                case SceneTransformTool::Scale:
                    hint = "Drag square to scale   Shift snaps by 0.1   Esc cancels";
                    break;
            }
            drawText(renderer, hint, MARGIN, y + 28, 2, MUTED, labelX - 2 * MARGIN);
            drawText(renderer, zoomLabel, labelX, y + 28, 2, TEXT, labelWidth);
        }
    }

    SceneLayout makeSceneLayout(int width, int height, bool searchOpen) {
        SceneLayout layout;
        layout.width = width;
        layout.height = height;
        const int right = width - MARGIN - INSPECTOR_WIDTH;
        const int workspaceHeight = std::max(0, height - WORKSPACE_Y - FOOTER_HEIGHT);
        const int left = MARGIN + HIERARCHY_WIDTH + GUTTER;
        layout.hierarchy = {MARGIN, WORKSPACE_Y, HIERARCHY_WIDTH, workspaceHeight};
        layout.canvas = {left, WORKSPACE_Y, std::max(0, right - GUTTER - left), workspaceHeight};
        layout.inspector = {right, WORKSPACE_Y, INSPECTOR_WIDTH, workspaceHeight};
        const int hierarchyStart = MARGIN + INSET;
        layout.rootRow = {hierarchyStart, WORKSPACE_Y + 72, HIERARCHY_WIDTH - 2 * INSET, 26};
        if (searchOpen) {
            layout.searchBox = layout.rootRow;
            layout.rootRow.y += layout.searchBox.h + 8;
        }
        const int rowsTop = layout.rootRow.y + layout.rootRow.h + 6;
        const int hierarchyControlsY = WORKSPACE_Y + workspaceHeight - INSET - HIERARCHY_BUTTON_HEIGHT;
        const int duplicateY = hierarchyControlsY - 6 - HIERARCHY_BUTTON_HEIGHT;
        const int clipboardY = duplicateY - 6 - HIERARCHY_BUTTON_HEIGHT;
        layout.visibleRows = std::max(0, clipboardY - 8 - rowsTop) / layout.rowHeight;
        layout.rows = {hierarchyStart, rowsTop, layout.rootRow.w, layout.visibleRows * layout.rowHeight};

        int x = MARGIN;
        const auto placeToolbar = [&](SceneAction action, int buttonWidth, int gap = 8) {
            layout.buttons[buttonIndex(action)] = {x, 48, buttonWidth, 31};
            x += buttonWidth + gap;
        };
        placeToolbar(SceneAction::New, 58);
        placeToolbar(SceneAction::Open, 67);
        placeToolbar(SceneAction::Save, 67);
        placeToolbar(SceneAction::SaveAs, 96, 16);
        placeToolbar(SceneAction::Undo, 66);
        placeToolbar(SceneAction::Redo, 66);
        placeToolbar(SceneAction::AddTilemap, 72, 16);
        placeToolbar(SceneAction::Play, 78);
        placeToolbar(SceneAction::AddScene, 96, 4);
        placeToolbar(SceneAction::SaveBranch, 138);

        const int actionsY = WORKSPACE_Y + 34;
        const int findWidth = 64;
        layout.buttons[buttonIndex(SceneAction::Find)] = {hierarchyStart + layout.rootRow.w - findWidth,
                                                          WORKSPACE_Y + 6, findWidth, 26};
        layout.buttons[buttonIndex(SceneAction::AddNode)] = {hierarchyStart, actionsY, 78, HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::AddSprite)] = {hierarchyStart + 84, actionsY, 96, HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::Remove)] = {hierarchyStart + 186, actionsY, 22, HIERARCHY_BUTTON_HEIGHT};
        const int clipboardButtonWidth = (layout.rootRow.w - 6) / 2;
        layout.buttons[buttonIndex(SceneAction::CopyBranch)] = {hierarchyStart, clipboardY, clipboardButtonWidth,
                                                                HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::PasteBranch)] = {hierarchyStart + clipboardButtonWidth + 6,
                                                                 clipboardY, clipboardButtonWidth, HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::DuplicateBranch)] = {hierarchyStart, duplicateY, layout.rootRow.w,
                                                                     HIERARCHY_BUTTON_HEIGHT};

        layout.buttons[buttonIndex(SceneAction::MoveEarlier)] = {hierarchyStart, hierarchyControlsY, 56,
                                                                 HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::MoveLater)] = {hierarchyStart + 62, hierarchyControlsY, 62,
                                                               HIERARCHY_BUTTON_HEIGHT};
        layout.buttons[buttonIndex(SceneAction::Reparent)] = {hierarchyStart + 130, hierarchyControlsY, 78,
                                                              HIERARCHY_BUTTON_HEIGHT};

        const int inspectorX = layout.inspector.x + INSET;
        const int inspectorWidth = INSPECTOR_WIDTH - 2 * INSET;
        const int rotateWidth = 82;
        const int rotateX = inspectorX + inspectorWidth - rotateWidth;
        const int scaleWidth = 70;
        layout.buttons[buttonIndex(SceneAction::Scale)] = {rotateX - 6 - scaleWidth, WORKSPACE_Y + 6, scaleWidth, 26};
        layout.buttons[buttonIndex(SceneAction::Rotate)] = {rotateX, WORKSPACE_Y + 6, rotateWidth, 26};
        layout.buttons[buttonIndex(SceneAction::Transform)] = {inspectorX, WORKSPACE_Y + 98, inspectorWidth, 30};
        layout.buttons[buttonIndex(SceneAction::ToggleVisible)] = {inspectorX + inspectorWidth - 80,
                                                                  WORKSPACE_Y + 227, 80, 30};
        layout.buttons[buttonIndex(SceneAction::EditAsset)] = {inspectorX, WORKSPACE_Y + 286, inspectorWidth, 30};

        const int gridControlsY = height - FOOTER_HEIGHT + 12;
        const int snapX = width - MARGIN - 64;
        const int spacingX = snapX - 6 - 72;
        layout.buttons[buttonIndex(SceneAction::ToggleGrid)] = {spacingX - 6 - 64, gridControlsY, 64, 22};
        layout.buttons[buttonIndex(SceneAction::GridSpacing)] = {spacingX, gridControlsY, 72, 22};
        layout.buttons[buttonIndex(SceneAction::ToggleSnap)] = {snapX, gridControlsY, 64, 22};
        return layout;
    }

    std::optional<SceneAction> sceneActionAt(SDL_Point point, const SceneLayout& layout) {
        for (std::size_t index = 0; index < layout.buttons.size(); ++index) {
            if (SDL_PointInRect(&point, &layout.buttons[index])) {
                return static_cast<SceneAction>(index);
            }
        }
        return std::nullopt;
    }

    bool sceneDisclosureAt(SDL_Point point, const SceneLayout& layout, std::size_t offset,
                           const SceneRow& row, bool filtering) {
        const auto disclosure = hierarchyDisclosure(hierarchyRow(layout, offset), row);
        return !filtering && row.hasChildren && SDL_PointInRect(&point, &disclosure);
    }

    void drawSceneGrid(SDL_Renderer* renderer, SDL_Point canvasSize, const SceneGridLines& grid) {
        if (canvasSize.x <= 0 || canvasSize.y <= 0) {
            return;
        }
        SDL_SetRenderDrawColor(renderer, GRID.r, GRID.g, GRID.b, GRID.a);
        for (double line = grid.firstX; line < canvasSize.x; line += grid.step) {
            const int x = static_cast<int>(std::lround(line));
            SDL_RenderDrawLine(renderer, x, 0, x, canvasSize.y - 1);
        }
        for (double line = grid.firstY; line < canvasSize.y; line += grid.step) {
            const int y = static_cast<int>(std::lround(line));
            SDL_RenderDrawLine(renderer, 0, y, canvasSize.x - 1, y);
        }
    }

    void drawSceneEditor(SDL_Renderer* renderer, const SceneLayout& layout, const SceneDocument& document,
                         const std::vector<SceneRow>& rows, std::size_t firstRow,
                         std::optional<SDL_FPoint> anchor, SceneViewMode mode, bool animationsPaused,
                         float zoom, const SceneGridSettings& grid, bool hasCopiedBranch,
                         std::optional<SceneSearchView> search, SceneTransformView transform, std::string_view status) {
        const bool playing = mode == SceneViewMode::Playing;
        const bool editing = mode == SceneViewMode::Editing;
        const bool visibleAnchor = anchor && canvasContainsAnchor(layout.canvas, *anchor);
        const auto tool = visibleAnchor && editing ? transform.tool : SceneTransformTool::Move;
        drawToolbar(renderer, layout, document, mode);
        drawHierarchy(renderer, layout, document, rows, firstRow, mode, hasCopiedBranch, search);
        drawInspector(renderer, layout, document, editing, transform);
        outline(renderer, layout.canvas, playing ? SPRITE : BORDER);
        if (visibleAnchor) {
            drawCanvasHandles(renderer, layout.canvas, *anchor, tool);
        }
        drawFooter(renderer, layout, status, mode, animationsPaused, zoom, grid, tool);
    }
}
