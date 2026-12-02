#pragma once

#include <SDL2/SDL.h>
#include <string>
#include <string_view>
#include <vector>

namespace Tweny2 {
    class TilemapData;
}

namespace Tweny2Editor {
    namespace Ui {
        void fill(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color value);
        void outline(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color value);
        int textWidth(std::string_view text, int scale);
        void drawText(SDL_Renderer* renderer, std::string_view text, int x, int y,
                      int scale, SDL_Color value, int maxWidth);
        void centerText(SDL_Renderer* renderer, std::string_view text, const SDL_Rect& rect,
                        int scale, SDL_Color value);
        void drawButton(SDL_Renderer* renderer, const SDL_Rect& rect, std::string_view text,
                        bool enabled, bool active = false);
    }

    struct EditorLayout {
        int width = 0;
        int height = 0;
        SDL_Rect canvas{};
        SDL_Rect palette{};
        SDL_Rect newButton{};
        SDL_Rect openButton{};
        SDL_Rect saveButton{};
        SDL_Rect saveAsButton{};
        SDL_Rect undoButton{};
        SDL_Rect redoButton{};
        SDL_Rect fitButton{};
        SDL_Rect gridButton{};
        SDL_Rect playButton{};
        SDL_Rect solidButton{};
        int paletteColumns = 0;
        int visiblePaletteRows = 0;
    };

    struct EditorViewState {
        int tileSize = 32;
        int tilesetColumns = 1;
        int tileCount = 0;
        int selectedTile = 0;
        int paletteRow = 0;
        float zoom = 1.0f;
        float panX = 0.0f;
        float panY = 0.0f;
        SDL_Point hoverTile{-1, -1};
        bool hasDocument = false;
        bool playing = false;
        SDL_FRect playtestBody{};
        std::vector<int> solidTiles{2};
        bool grid = true;
        bool dirty = false;
        bool canUndo = false;
        bool canRedo = false;
        std::string fileName;
        std::string status;
    };

    EditorLayout makeEditorLayout(int width, int height);
    int paletteTileAt(const EditorLayout& layout, const EditorViewState& state, SDL_Point position);
    void drawEditor(SDL_Renderer* renderer, SDL_Texture* tileset, const Tweny2::TilemapData& map,
                    const EditorLayout& layout, const EditorViewState& state);
}
