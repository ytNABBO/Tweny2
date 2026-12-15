#pragma once

#include <SDL2/SDL.h>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace Tweny2 {
    struct Scene2DAsset;
}

namespace Tweny2SceneEditor {
    class SceneDocument;
    struct SceneGridLines;

    enum class SceneAction {
        New, Open, Save, SaveAs, Undo, Redo, AddNode, AddSprite, AddTilemap, Remove, Transform, EditAsset,
        ToggleVisible, MoveEarlier, MoveLater, Reparent, Play, AddScene, SaveBranch, DuplicateBranch,
        ToggleGrid, GridSpacing, ToggleSnap, CopyBranch, PasteBranch, Count
    };

    enum class SceneViewMode { Editing, ChoosingParent, Playing };

    struct SceneLayout {
        int width = 0;
        int height = 0;
        SDL_Rect canvas{};
        SDL_Rect hierarchy{};
        SDL_Rect rows{};
        SDL_Rect rootRow{};
        SDL_Rect inspector{};
        int visibleRows = 0;
        int rowHeight = 24;
        std::array<SDL_Rect, static_cast<std::size_t>(SceneAction::Count)> buttons{};
    };

    struct SceneRow {
        std::size_t node;
        int depth;
    };

    struct SceneGridSettings {
        int spacing = 16;
        bool visible = false;
        bool snapping = false;
    };

    SceneLayout makeSceneLayout(int width, int height);
    std::optional<SceneAction> sceneActionAt(SDL_Point point, const SceneLayout& layout);
    std::vector<SceneRow> sceneRows(const Tweny2::Scene2DAsset& asset);
    void drawSceneGrid(SDL_Renderer* renderer, SDL_Point canvasSize, const SceneGridLines& grid);
    void drawSceneEditor(SDL_Renderer* renderer, const SceneLayout& layout, const SceneDocument& document,
                         const std::vector<SceneRow>& rows, std::size_t firstRow,
                         std::optional<SDL_FPoint> anchor, SceneViewMode mode, bool animationsPaused,
                         float zoom, const SceneGridSettings& grid, bool hasCopiedBranch, std::string_view status);
}
