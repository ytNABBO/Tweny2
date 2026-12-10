#include "EditorView.h"
#include "graphics/TilemapData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

namespace Tweny2Editor {
    namespace {
        constexpr int MARGIN = 16;
        constexpr int TOOLBAR_Y = 48;
        constexpr int TOOLBAR_HEIGHT = 31;
        constexpr int WORKSPACE_Y = 94;
        constexpr int FOOTER_HEIGHT = 56;
        constexpr int SIDEBAR_INSET = 12;
        constexpr int PALETTE_CELL_SIZE = 64;
        constexpr int PALETTE_COLUMNS = 3;
        constexpr int SIDEBAR_WIDTH = PALETTE_COLUMNS * PALETTE_CELL_SIZE + 2 * SIDEBAR_INSET;
        constexpr int PALETTE_TOP = 68;
        constexpr int PALETTE_BOTTOM = 30;

        constexpr SDL_Color BACKGROUND{17, 24, 35, 255};
        constexpr SDL_Color PANEL{23, 33, 47, 255};
        constexpr SDL_Color CONTROL{31, 44, 60, 255};
        constexpr SDL_Color BORDER{51, 69, 89, 255};
        constexpr SDL_Color TEXT{235, 243, 251, 255};
        constexpr SDL_Color MUTED{154, 174, 195, 255};
        constexpr SDL_Color DISABLED{111, 130, 151, 255};
        constexpr SDL_Color ACCENT{119, 227, 207, 255};
        constexpr SDL_Color ACCENT_BACKGROUND{35, 65, 69, 255};
        constexpr SDL_Color WARNING{255, 195, 121, 255};
        constexpr SDL_Color WORKSPACE{13, 20, 29, 255};
        constexpr SDL_Color WORKSPACE_GRID{26, 38, 51, 255};
        constexpr SDL_Color CHECKER_DARK{32, 45, 59, 255};
        constexpr SDL_Color CHECKER_LIGHT{42, 56, 71, 255};
        constexpr SDL_Color MAP_GRID{15, 23, 35, 115};

        using Glyph = std::array<std::uint8_t, 7>;

        // Five pixels per row. Printable ASCII keeps filenames and status messages readable.
        constexpr Glyph FONT[] = {
            {0, 0, 0, 0, 0, 0, 0},          // space
            {4, 4, 4, 4, 4, 0, 4},          // !
            {10, 10, 10, 0, 0, 0, 0},       // "
            {10, 10, 31, 10, 31, 10, 10},   // #
            {4, 15, 20, 14, 5, 30, 4},      // $
            {25, 26, 2, 4, 8, 11, 19},      // %
            {12, 18, 20, 8, 21, 18, 13},    // &
            {4, 4, 8, 0, 0, 0, 0},          // '
            {2, 4, 8, 8, 8, 4, 2},          // (
            {8, 4, 2, 2, 2, 4, 8},          // )
            {0, 4, 21, 14, 21, 4, 0},       // *
            {0, 4, 4, 31, 4, 4, 0},         // +
            {0, 0, 0, 0, 0, 4, 8},          // ,
            {0, 0, 0, 31, 0, 0, 0},         // -
            {0, 0, 0, 0, 0, 0, 4},          // .
            {1, 2, 2, 4, 8, 8, 16},         // /
            {14, 17, 19, 21, 25, 17, 14},   // 0
            {4, 12, 4, 4, 4, 4, 14},        // 1
            {14, 17, 1, 2, 4, 8, 31},       // 2
            {30, 1, 1, 14, 1, 1, 30},       // 3
            {2, 6, 10, 18, 31, 2, 2},       // 4
            {31, 16, 16, 30, 1, 1, 30},     // 5
            {6, 8, 16, 30, 17, 17, 14},     // 6
            {31, 1, 2, 4, 8, 8, 8},         // 7
            {14, 17, 17, 14, 17, 17, 14},   // 8
            {14, 17, 17, 15, 1, 2, 12},     // 9
            {0, 0, 4, 0, 0, 4, 0},          // :
            {0, 0, 4, 0, 0, 4, 8},          // ;
            {2, 4, 8, 16, 8, 4, 2},         // <
            {0, 0, 31, 0, 31, 0, 0},        // =
            {8, 4, 2, 1, 2, 4, 8},          // >
            {14, 17, 1, 2, 4, 0, 4},        // ?
            {14, 17, 23, 21, 23, 16, 14},   // @
            {14, 17, 17, 31, 17, 17, 17},   // A
            {30, 17, 17, 30, 17, 17, 30},   // B
            {14, 17, 16, 16, 16, 17, 14},   // C
            {30, 17, 17, 17, 17, 17, 30},   // D
            {31, 16, 16, 30, 16, 16, 31},   // E
            {31, 16, 16, 30, 16, 16, 16},   // F
            {14, 17, 16, 23, 17, 17, 15},   // G
            {17, 17, 17, 31, 17, 17, 17},   // H
            {14, 4, 4, 4, 4, 4, 14},        // I
            {7, 2, 2, 2, 18, 18, 12},       // J
            {17, 18, 20, 24, 20, 18, 17},   // K
            {16, 16, 16, 16, 16, 16, 31},   // L
            {17, 27, 21, 21, 17, 17, 17},   // M
            {17, 25, 21, 19, 17, 17, 17},   // N
            {14, 17, 17, 17, 17, 17, 14},   // O
            {30, 17, 17, 30, 16, 16, 16},   // P
            {14, 17, 17, 17, 21, 18, 13},   // Q
            {30, 17, 17, 30, 20, 18, 17},   // R
            {15, 16, 16, 14, 1, 1, 30},     // S
            {31, 4, 4, 4, 4, 4, 4},         // T
            {17, 17, 17, 17, 17, 17, 14},   // U
            {17, 17, 17, 17, 17, 10, 4},    // V
            {17, 17, 17, 21, 21, 27, 17},   // W
            {17, 17, 10, 4, 10, 17, 17},    // X
            {17, 17, 10, 4, 4, 4, 4},       // Y
            {31, 1, 2, 4, 8, 16, 31},       // Z
            {14, 8, 8, 8, 8, 8, 14},        // [
            {16, 8, 8, 4, 2, 2, 1},         // backslash
            {14, 2, 2, 2, 2, 2, 14},        // ]
            {4, 10, 17, 0, 0, 0, 0},        // ^
            {0, 0, 0, 0, 0, 0, 31},         // _
            {8, 4, 0, 0, 0, 0, 0},          // `
            {0, 0, 14, 1, 15, 17, 15},      // a
            {16, 16, 22, 25, 17, 17, 30},   // b
            {0, 0, 14, 17, 16, 17, 14},     // c
            {1, 1, 13, 19, 17, 17, 15},     // d
            {0, 0, 14, 17, 31, 16, 14},     // e
            {6, 9, 8, 30, 8, 8, 8},         // f
            {0, 0, 15, 17, 15, 1, 14},      // g
            {16, 16, 22, 25, 17, 17, 17},   // h
            {4, 0, 12, 4, 4, 4, 14},        // i
            {2, 0, 6, 2, 2, 18, 12},        // j
            {16, 16, 18, 20, 24, 20, 18},   // k
            {12, 4, 4, 4, 4, 4, 14},        // l
            {0, 0, 26, 21, 21, 21, 21},     // m
            {0, 0, 22, 25, 17, 17, 17},     // n
            {0, 0, 14, 17, 17, 17, 14},     // o
            {0, 0, 30, 17, 30, 16, 16},     // p
            {0, 0, 15, 17, 15, 1, 1},       // q
            {0, 0, 22, 25, 16, 16, 16},     // r
            {0, 0, 15, 16, 14, 1, 30},      // s
            {8, 8, 30, 8, 8, 9, 6},         // t
            {0, 0, 17, 17, 17, 19, 13},     // u
            {0, 0, 17, 17, 17, 10, 4},      // v
            {0, 0, 17, 17, 21, 21, 10},     // w
            {0, 0, 17, 10, 4, 10, 17},      // x
            {0, 0, 17, 17, 15, 1, 14},      // y
            {0, 0, 31, 2, 4, 8, 31},        // z
            {3, 4, 4, 8, 4, 4, 3},          // {
            {4, 4, 4, 4, 4, 4, 4},          // |
            {24, 4, 4, 2, 4, 4, 24},        // }
            {0, 0, 8, 21, 2, 0, 0},         // ~
        };
        static_assert(std::size(FONT) == 95);

        void color(SDL_Renderer* renderer, SDL_Color value) {
            SDL_SetRenderDrawColor(renderer, value.r, value.g, value.b, value.a);
        }
    }

    namespace Ui {
        void fill(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color value) {
            color(renderer, value);
            SDL_RenderFillRect(renderer, &rect);
        }

        void outline(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color value) {
            color(renderer, value);
            SDL_RenderDrawRect(renderer, &rect);
        }

        int textWidth(std::string_view text, int scale) {
            return text.empty() ? 0 : (static_cast<int>(text.size()) * 6 - 1) * scale;
        }

        void drawText(SDL_Renderer* renderer, std::string_view text, int x, int y,
                      int scale, SDL_Color value, int maxWidth) {
            if (maxWidth < 5 * scale || text.empty()) {
                return;
            }
            const auto capacity = static_cast<std::size_t>((maxWidth + scale) / (6 * scale));
            const bool truncated = text.size() > capacity;
            const auto contentWidth = truncated && capacity > 3 ? capacity - 3 : capacity;
            const auto length = std::min(capacity, text.size());

            std::vector<SDL_Rect> pixels;
            pixels.reserve(length * 14);
            for (std::size_t index = 0; index < length; ++index) {
                unsigned char letter = index < contentWidth ? text[index] : '.';
                if (letter < ' ' || letter > '~') {
                    letter = '?';
                }
                const Glyph& glyph = FONT[letter - ' '];
                for (int row = 0; row < 7; ++row) {
                    for (int column = 0; column < 5; ++column) {
                        if (glyph[row] & (16 >> column)) {
                            pixels.push_back({x + column * scale, y + row * scale, scale, scale});
                        }
                    }
                }
                x += 6 * scale;
            }
            if (!pixels.empty()) {
                color(renderer, value);
                SDL_RenderFillRects(renderer, pixels.data(), static_cast<int>(pixels.size()));
            }
        }

        void centerText(SDL_Renderer* renderer, std::string_view text, const SDL_Rect& rect,
                        int scale, SDL_Color value) {
            drawText(renderer, text, rect.x + std::max(0, (rect.w - textWidth(text, scale)) / 2),
                     rect.y + (rect.h - 7 * scale) / 2, scale, value, rect.w);
        }

        void drawButton(SDL_Renderer* renderer, const SDL_Rect& rect, std::string_view text,
                        bool enabled, bool active) {
            active = enabled && active;
            fill(renderer, rect, active ? ACCENT_BACKGROUND : enabled ? CONTROL : PANEL);
            outline(renderer, rect, active ? ACCENT : BORDER);
            centerText(renderer, text, rect, 2, active ? ACCENT : enabled ? TEXT : DISABLED);
        }
    }

    namespace {
        using Ui::centerText;
        using Ui::drawButton;
        using Ui::drawText;
        using Ui::fill;
        using Ui::outline;
        using Ui::textWidth;

        void drawTile(SDL_Renderer* renderer, SDL_Texture* tileset, const EditorViewState& state,
                      int tile, const SDL_Rect& destination) {
            if (tileset == nullptr || state.tilesetColumns <= 0 || state.tileSize <= 0 ||
                tile <= 0 || tile > state.tileCount) {
                return;
            }

            const int index = tile - 1;
            const SDL_Rect source{(index % state.tilesetColumns) * state.tileSize,
                                  (index / state.tilesetColumns) * state.tileSize,
                                  state.tileSize, state.tileSize};
            SDL_RenderCopy(renderer, tileset, &source, &destination);
        }

        struct VisibleSpan {
            int begin;
            int end;
        };

        VisibleSpan visibleSpan(int viewportStart, int viewportLength, double origin, double cellSize,
                                int cellCount) {
            const double start = std::floor((viewportStart - origin) / cellSize);
            const double end = std::ceil((viewportStart + viewportLength - origin) / cellSize);
            const auto upperLimit = static_cast<double>(cellCount);
            return {static_cast<int>(std::clamp(start, 0.0, upperLimit)),
                    static_cast<int>(std::clamp(end, 0.0, upperLimit))};
        }

        int cellBoundary(double origin, int index, double cellSize) {
            return static_cast<int>(std::ceil(origin + index * cellSize));
        }

        SDL_Rect canvasCell(double originX, double originY, double cellSize, int column, int row) {
            const int left = cellBoundary(originX, column, cellSize);
            const int top = cellBoundary(originY, row, cellSize);
            return {left, top, cellBoundary(originX, column + 1, cellSize) - left,
                    cellBoundary(originY, row + 1, cellSize) - top};
        }

        void drawPlaytestPlayer(SDL_Renderer* renderer, const SDL_Rect& canvas,
                                const EditorViewState& state, double originX, double originY) {
            const auto& world = state.playtestBody;
            const double zoom = state.zoom;
            const double left = originX + world.x * zoom;
            const double top = originY + world.y * zoom;
            const double right = left + world.w * zoom;
            const double bottom = top + world.h * zoom;
            if (!(left < canvas.x + canvas.w && right > canvas.x &&
                  top < canvas.y + canvas.h && bottom > canvas.y && world.w > 0 && world.h > 0)) {
                return;
            }

            const int x = static_cast<int>(std::ceil(left));
            const int y = static_cast<int>(std::ceil(top));
            const SDL_Rect body{x, y, static_cast<int>(std::ceil(right)) - x,
                                static_cast<int>(std::ceil(bottom)) - y};
            fill(renderer, body, WARNING);
            if (body.w < 8 || body.h < 8) {
                return;
            }

            outline(renderer, body, WORKSPACE);
            fill(renderer, {body.x + 1, body.y + 1, body.w - 2, 1}, {255, 232, 178, 255});
            const SDL_Rect visor{body.x + body.w / 5, body.y + body.h / 3,
                                 body.w - 2 * (body.w / 5), std::max(2, body.h / 4)};
            fill(renderer, visor, {24, 43, 58, 255});
            fill(renderer, {visor.x + 1, visor.y + 1, std::max(1, visor.w / 3), 1}, ACCENT);
        }

        void drawMarkers(SDL_Renderer* renderer, const std::vector<Tweny2::TilemapMarker>& markers,
                         const SDL_Rect& canvas, const EditorViewState& state,
                         double originX, double originY, double cellSize) {
            const int radius = static_cast<int>(std::clamp(cellSize * 0.25, 4.0, 10.0));
            const auto drawMarker = [&](const Tweny2::TilemapMarker& marker, bool selected) {
                const double x = originX + (static_cast<double>(marker.column) + 0.5) * cellSize;
                const double y = originY + (static_cast<double>(marker.row) + 0.5) * cellSize;
                if (x + radius < canvas.x || x - radius >= canvas.x + canvas.w ||
                    y + radius < canvas.y || y - radius >= canvas.y + canvas.h) {
                    return;
                }
                const auto centerX = static_cast<int>(std::round(x));
                const auto centerY = static_cast<int>(std::round(y));
                color(renderer, WORKSPACE);
                for (int dy = -radius; dy <= radius; ++dy) {
                    const int halfWidth = radius - std::abs(dy);
                    SDL_RenderDrawLine(renderer, centerX - halfWidth, centerY + dy, centerX + halfWidth, centerY + dy);
                }
                color(renderer, selected ? ACCENT : WARNING);
                const int innerRadius = radius - 2;
                for (int dy = -innerRadius; dy <= innerRadius; ++dy) {
                    const int halfWidth = innerRadius - std::abs(dy);
                    SDL_RenderDrawLine(renderer, centerX - halfWidth, centerY + dy, centerX + halfWidth, centerY + dy);
                }
            };
            for (std::size_t index = 0; index < markers.size(); ++index) {
                if (state.activeMarker != index) {
                    drawMarker(markers[index], false);
                }
            }
            if (state.activeMarker && *state.activeMarker < markers.size()) {
                drawMarker(markers[*state.activeMarker], true);
            }
        }

        void drawMap(SDL_Renderer* renderer, SDL_Texture* tileset, const Tweny2::TilemapData& map,
                     const std::vector<Tweny2::TilemapLayer>& layers, const std::vector<Tweny2::TilemapMarker>& markers,
                     const SDL_Rect& canvas, const EditorViewState& state) {
            const double cellSize = state.tileSize * state.zoom;
            const double originX = canvas.x + static_cast<double>(state.panX);
            const double originY = canvas.y + static_cast<double>(state.panY);
            if (canvas.w <= 0 || canvas.h <= 0 || cellSize <= 0.0 || !std::isfinite(cellSize) ||
                !std::isfinite(originX) || !std::isfinite(originY)) {
                return;
            }

            SDL_RenderSetClipRect(renderer, &canvas);
            fill(renderer, canvas, WORKSPACE);
            if (!state.playing) {
                color(renderer, WORKSPACE_GRID);
                for (int x = canvas.x + 24; x < canvas.x + canvas.w; x += 24) {
                    SDL_RenderDrawLine(renderer, x, canvas.y, x, canvas.y + canvas.h);
                }
                for (int y = canvas.y + 24; y < canvas.y + canvas.h; y += 24) {
                    SDL_RenderDrawLine(renderer, canvas.x, y, canvas.x + canvas.w, y);
                }
            }

            const VisibleSpan columns = visibleSpan(canvas.x, canvas.w, originX, cellSize, map.columns());
            const VisibleSpan rows = visibleSpan(canvas.y, canvas.h, originY, cellSize, map.rows());
            for (int row = rows.begin; row < rows.end; ++row) {
                for (int column = columns.begin; column < columns.end; ++column) {
                    const SDL_Rect cell = canvasCell(originX, originY, cellSize, column, row);
                    if (cell.w <= 0 || cell.h <= 0) {
                        continue;
                    }
                    if (!state.playing) {
                        fill(renderer, cell, (column % 2 == row % 2) ? CHECKER_DARK : CHECKER_LIGHT);
                    }
                    drawTile(renderer, tileset, state, map.tileAt(column, row), cell);
                    for (const auto& layer : layers) {
                        drawTile(renderer, tileset, state, layer.data.tileAt(column, row), cell);
                    }
                }
            }

            if (!state.playing && state.grid && columns.begin < columns.end && rows.begin < rows.end) {
                const int left = cellBoundary(originX, columns.begin, cellSize);
                const int right = cellBoundary(originX, columns.end, cellSize);
                const int top = cellBoundary(originY, rows.begin, cellSize);
                const int bottom = cellBoundary(originY, rows.end, cellSize);
                color(renderer, MAP_GRID);
                for (int column = columns.begin; column < columns.end; ++column) {
                    const int x = cellBoundary(originX, column, cellSize);
                    SDL_RenderDrawLine(renderer, x, top, x, bottom - 1);
                }
                for (int row = rows.begin; row < rows.end; ++row) {
                    const int y = cellBoundary(originY, row, cellSize);
                    SDL_RenderDrawLine(renderer, left, y, right - 1, y);
                }
            }

            const SDL_Point hover = state.hoverTile;
            if (state.playing) {
                drawPlaytestPlayer(renderer, canvas, state, originX, originY);
            } else if (hover.x >= columns.begin && hover.x < columns.end && hover.y >= rows.begin && hover.y < rows.end) {
                const SDL_Rect cell = canvasCell(originX, originY, cellSize, hover.x, hover.y);
                fill(renderer, cell, {119, 227, 207, 32});
                outline(renderer, cell, ACCENT);
                if (cell.w > 3 && cell.h > 3) {
                    outline(renderer, {cell.x + 1, cell.y + 1, cell.w - 2, cell.h - 2}, ACCENT);
                }
            }
            if (state.markerMode && !state.playing) {
                drawMarkers(renderer, markers, canvas, state, originX, originY, cellSize);
            }

            SDL_RenderSetClipRect(renderer, nullptr);
            outline(renderer, canvas, BORDER);
        }

        void drawEmptyWorkspace(SDL_Renderer* renderer, const SDL_Rect& canvas) {
            if (canvas.w <= 0 || canvas.h <= 0) {
                return;
            }
            fill(renderer, canvas, WORKSPACE);
            outline(renderer, canvas, BORDER);
            if (canvas.h < 72) {
                return;
            }
            const int middle = canvas.y + canvas.h / 2;
            const SDL_Rect title{canvas.x + 12, middle - 35, canvas.w - 24, 28};
            const SDL_Rect hint{canvas.x + 12, middle + 2, canvas.w - 24, 22};
            centerText(renderer, "No map open", title, 3, TEXT);
            centerText(renderer, "Choose New or Open.", hint, 2, MUTED);
        }

        bool isSolidTile(const EditorViewState& state, int tile) {
            return tile > 0 && std::find(state.solidTiles.begin(), state.solidTiles.end(), tile) != state.solidTiles.end();
        }

        void drawPaletteTile(SDL_Renderer* renderer, SDL_Texture* tileset, const EditorViewState& state,
                             int tile, int x, int y) {
            const bool selected = tile == state.selectedTile;
            const SDL_Rect card{x + 3, y + 3, PALETTE_CELL_SIZE - 6, PALETTE_CELL_SIZE - 6};
            const SDL_Rect thumbnail{x + 16, y + 8, 32, 32};
            fill(renderer, card, selected ? ACCENT_BACKGROUND : CONTROL);
            outline(renderer, card, selected ? ACCENT : BORDER);
            fill(renderer, thumbnail, CHECKER_DARK);
            drawTile(renderer, tileset, state, tile, thumbnail);
            if (isSolidTile(state, tile)) {
                fill(renderer, {x + 8, y + 11, 3, 26}, WARNING);
            }
            if (tile == 0) {
                outline(renderer, thumbnail, BORDER);
                color(renderer, selected ? ACCENT : MUTED);
                SDL_RenderDrawLine(renderer, x + 24, y + 32, x + 39, y + 17);
                SDL_RenderDrawLine(renderer, x + 24, y + 33, x + 39, y + 18);
            }
            const SDL_Rect label{x + 3, y + 45, PALETTE_CELL_SIZE - 6, 13};
            const std::string tileLabel = tile == 0 ? "ERASE" : std::to_string(tile);
            centerText(renderer, tileLabel, label, tileLabel.size() <= 4 ? 2 : 1, selected ? ACCENT : TEXT);
        }

        void drawPalette(SDL_Renderer* renderer, SDL_Texture* tileset, const EditorLayout& layout,
                         const EditorViewState& state) {
            const auto& panel = layout.palettePanel;
            fill(renderer, panel, PANEL);
            outline(renderer, panel, BORDER);

            drawText(renderer, "TILES", layout.palette.x, panel.y + 14, 2,
                     state.hasDocument ? TEXT : DISABLED, 62);
            const bool canSetSolid = state.hasDocument && !state.playing && !state.markerMode &&
                                     state.selectedTile > 0 && state.selectedTile <= state.tileCount;
            drawButton(renderer, layout.solidButton, "SOLID", canSetSolid, isSolidTile(state, state.selectedTile));
            if (!state.hasDocument) {
                return;
            }

            const int tileCount = std::max(0, state.tileCount);
            const std::string tileCountLabel = std::to_string(tileCount);
            const int tileCountWidth = textWidth(tileCountLabel, 2);
            drawText(renderer, tileCountLabel, layout.palette.x + layout.palette.w - tileCountWidth,
                     panel.y + 14, 2, MUTED, tileCountWidth);

            const std::string brush = state.selectedTile == 0 ? "Eraser" : "Tile " + std::to_string(state.selectedTile);
            drawText(renderer, brush, layout.palette.x, panel.y + 39, 2, ACCENT,
                     layout.solidButton.x - layout.palette.x - 6);
            color(renderer, BORDER);
            SDL_RenderDrawLine(renderer, layout.palette.x, panel.y + 61,
                               layout.palette.x + layout.palette.w - 1, panel.y + 61);

            const int firstRow = std::max(0, state.paletteRow);
            for (int row = 0; row < layout.visiblePaletteRows; ++row) {
                for (int column = 0; column < layout.paletteColumns; ++column) {
                    const auto tile = (static_cast<long long>(firstRow) + row) * layout.paletteColumns + column;
                    if (tile > tileCount) {
                        break;
                    }
                    drawPaletteTile(renderer, tileset, state, static_cast<int>(tile),
                                    layout.palette.x + column * PALETTE_CELL_SIZE,
                                    layout.palette.y + row * PALETTE_CELL_SIZE);
                }
            }

            const int legendY = panel.y + panel.h - 22;
            fill(renderer, {layout.palette.x, legendY, 3, 14}, WARNING);
            drawText(renderer, "Solid tile", layout.palette.x + 10, legendY, 2, MUTED, 118);
            const int totalRows = tileCount / layout.paletteColumns + 1;
            if (layout.visiblePaletteRows < totalRows && layout.visiblePaletteRows > 0) {
                const std::string scroll = std::to_string(firstRow + 1) + "/" + std::to_string(totalRows);
                const int scale = textWidth(scroll, 2) <= layout.palette.w - 132 ? 2 : 1;
                const int width = textWidth(scroll, scale);
                const int x = std::max(layout.palette.x + 132, layout.palette.x + layout.palette.w - width);
                drawText(renderer, scroll, x, legendY + (14 - 7 * scale) / 2, scale, MUTED,
                         layout.palette.x + layout.palette.w - x);
            }
            if (state.playing || state.markerMode) {
                fill(renderer, {panel.x + 1, panel.y + 1, panel.w - 2, panel.h - 2}, {13, 20, 29, 110});
            }
        }

        void drawListScrollbar(SDL_Renderer* renderer, const SDL_Rect& list, std::size_t offset,
                               std::size_t visible, std::size_t count) {
            if (list.h <= 0 || count <= visible) {
                return;
            }
            const SDL_Rect track{list.x + list.w + 5, list.y, 3, list.h};
            const int thumbHeight = std::max(6, static_cast<int>(track.h * static_cast<double>(visible) / count));
            const double position = static_cast<double>(offset) / (count - visible);
            const int thumbY = track.y + static_cast<int>(position * (track.h - thumbHeight));
            fill(renderer, track, BORDER);
            fill(renderer, {track.x, thumbY, track.w, thumbHeight}, MUTED);
        }

        void drawLayers(SDL_Renderer* renderer, const std::vector<Tweny2::TilemapLayer>& layers,
                        const EditorLayout& layout, const EditorViewState& state) {
            const auto& panel = layout.layersPanel;
            fill(renderer, panel, PANEL);
            outline(renderer, panel, BORDER);
            const bool editable = state.hasDocument && !state.playing;
            const bool overlaySelected = state.activeLayer > 0 && state.activeLayer <= layers.size();
            drawText(renderer, "LAYERS", layout.layerList.x, panel.y + 13, 2,
                     state.hasDocument ? TEXT : DISABLED, 86);
            drawButton(renderer, layout.addLayerButton, "+", editable);
            drawButton(renderer, layout.removeLayerButton, "-", editable && overlaySelected);
            drawButton(renderer, layout.layerUpButton, "UP", editable && overlaySelected && state.activeLayer < layers.size());
            drawButton(renderer, layout.layerDownButton, "DOWN", editable && overlaySelected && state.activeLayer > 1);
            const bool selectedCollision = state.hasDocument && (!overlaySelected || layers[state.activeLayer - 1].collidable);
            drawButton(renderer, layout.layerCollisionButton, "COLLIDE", editable && overlaySelected, selectedCollision);

            if (!state.hasDocument) {
                return;
            }
            const auto count = layers.size() + 1;
            for (int row = 0; row < layout.visibleLayerRows; ++row) {
                const auto displayRow = state.layerRow + static_cast<std::size_t>(row);
                if (displayRow >= count) {
                    break;
                }
                const auto index = count - 1 - displayRow;
                const bool selected = index == state.activeLayer;
                const bool blocks = index == 0 || layers[index - 1].collidable;
                const std::string_view name = index == 0 ? "Base" : std::string_view(layers[index - 1].name);
                const SDL_Rect item{layout.layerList.x, layout.layerList.y + row * layout.layerRowHeight,
                                    layout.layerList.w, layout.layerRowHeight - 2};
                fill(renderer, item, selected ? ACCENT_BACKGROUND : CONTROL);
                outline(renderer, item, selected ? ACCENT : BORDER);
                drawText(renderer, name, item.x + 7, item.y + 3, 2, selected ? ACCENT : TEXT, item.w - 24);
                if (blocks) {
                    fill(renderer, {item.x + item.w - 11, item.y + 4, 3, item.h - 8}, WARNING);
                }
            }
            drawListScrollbar(renderer, layout.layerList, state.layerRow, layout.visibleLayerRows, count);
            if (state.playing) {
                fill(renderer, {panel.x + 1, panel.y + 1, panel.w - 2, panel.h - 2}, {13, 20, 29, 110});
            }
        }

        void drawMarkerPanel(SDL_Renderer* renderer, const std::vector<Tweny2::TilemapMarker>& markers,
                             const EditorLayout& layout, const EditorViewState& state) {
            const auto& panel = layout.layersPanel;
            fill(renderer, panel, PANEL);
            outline(renderer, panel, BORDER);
            const bool editable = state.hasDocument && !state.playing;
            const bool selected = state.activeMarker && *state.activeMarker < markers.size();
            drawText(renderer, "MARKERS", layout.layerList.x, panel.y + 13, 2, TEXT, 100);
            drawButton(renderer, layout.addLayerButton, "+", editable, state.markerPlacement == MarkerPlacement::Add);
            drawButton(renderer, layout.removeLayerButton, "-", editable && selected);
            drawButton(renderer, layout.moveMarkerButton, "MOVE", editable && selected, state.markerPlacement == MarkerPlacement::Move);
            drawButton(renderer, layout.renameMarkerButton, "RENAME", editable && selected);

            for (int row = 0; row < layout.visibleLayerRows; ++row) {
                const auto index = state.markerRow + static_cast<std::size_t>(row);
                if (index >= markers.size()) {
                    break;
                }
                const bool active = state.activeMarker == index;
                const SDL_Rect item{layout.layerList.x, layout.layerList.y + row * layout.layerRowHeight,
                                    layout.layerList.w, layout.layerRowHeight - 2};
                fill(renderer, item, active ? ACCENT_BACKGROUND : CONTROL);
                outline(renderer, item, active ? ACCENT : BORDER);
                drawText(renderer, markers[index].name, item.x + 7, item.y + 3, 2, active ? ACCENT : TEXT, item.w - 14);
            }
            drawListScrollbar(renderer, layout.layerList, state.markerRow, layout.visibleLayerRows, markers.size());
            if (state.playing) {
                fill(renderer, {panel.x + 1, panel.y + 1, panel.w - 2, panel.h - 2}, {13, 20, 29, 110});
            }
        }

        void drawToolbar(SDL_Renderer* renderer, const EditorLayout& layout, const EditorViewState& state) {
            fill(renderer, {0, 0, layout.width, WORKSPACE_Y - 9}, PANEL);
            drawText(renderer, "TWENY2", MARGIN, 17, 2, ACCENT, 72);
            drawText(renderer, "TILEMAP EDITOR", 101, 17, 2, TEXT, 170);

            if (state.hasDocument) {
                const SDL_Rect indicator{layout.width - MARGIN - 114, 12, 114, 25};
                const bool unsaved = state.dirty && !state.playing;
                fill(renderer, indicator, unsaved ? CONTROL : ACCENT_BACKGROUND);
                outline(renderer, indicator, unsaved ? BORDER : ACCENT_BACKGROUND);
                centerText(renderer, state.playing ? "PLAYTEST" : unsaved ? "UNSAVED" : "SAVED",
                           indicator, 2, unsaved ? WARNING : ACCENT);
                color(renderer, BORDER);
                SDL_RenderDrawLine(renderer, 283, 13, 283, 34);
                drawText(renderer, state.fileName, 299, 17, 2, MUTED, indicator.x - 315);
            }

            const bool editable = state.hasDocument && !state.playing;
            drawButton(renderer, layout.newButton, "NEW", !state.playing, !state.hasDocument);
            drawButton(renderer, layout.openButton, "OPEN", !state.playing);
            drawButton(renderer, layout.saveButton, "SAVE", editable, state.dirty);
            drawButton(renderer, layout.saveAsButton, "SAVE AS", editable);
            drawButton(renderer, layout.undoButton, "UNDO", editable && state.canUndo);
            drawButton(renderer, layout.redoButton, "REDO", editable && state.canRedo);
            drawButton(renderer, layout.fitButton, "FIT", editable);
            drawButton(renderer, layout.gridButton, "GRID", editable, state.grid);
            drawButton(renderer, layout.playButton, state.playing ? "STOP" : "PLAY", state.hasDocument, true);
            drawButton(renderer, layout.markerModeButton, "MARK", editable, state.markerMode);
        }

        void drawStatus(SDL_Renderer* renderer, const Tweny2::TilemapData& map,
                        const EditorLayout& layout, const EditorViewState& state) {
            const int footerY = layout.height - FOOTER_HEIGHT + 10;
            fill(renderer, {0, footerY, layout.width, FOOTER_HEIGHT - 10}, PANEL);
            color(renderer, BORDER);
            SDL_RenderDrawLine(renderer, 0, footerY, layout.width, footerY);

            std::string metrics;
            if (state.hasDocument) {
                const auto zoomPercent = static_cast<int>(std::lround(state.zoom * 100.0));
                metrics = std::to_string(map.columns()) + "x" + std::to_string(map.rows()) +
                          "  " + std::to_string(zoomPercent) + "%";
                if (!state.playing && state.hoverTile.x >= 0 && state.hoverTile.y >= 0) {
                    metrics += "   COL " + std::to_string(state.hoverTile.x) +
                               " ROW " + std::to_string(state.hoverTile.y);
                }
            }
            const int scale = textWidth(metrics, 2) <= layout.width / 2 ? 2 : 1;
            const int positionWidth = textWidth(metrics, scale);
            const int positionX = layout.width - MARGIN - positionWidth;
            drawText(renderer, metrics, positionX, footerY + 9 + (14 - 7 * scale) / 2, scale, MUTED, positionWidth);
            std::string_view status = state.status;
            if (status.empty() && state.hasDocument && !state.playing) {
                status = "Ready";
            }
            drawText(renderer, status, MARGIN, footerY + 9, 2, TEXT, positionX - 2 * MARGIN);
            if (state.hasDocument) {
                std::string_view controls = "LMB paint   RMB erase   MMB pan   Wheel zoom   Ctrl+S save";
                if (state.playing) {
                    controls = "WASD / Arrows move   Esc / F5 stop";
                } else if (state.markerMode) {
                    controls = "Click a tile to place or select   MMB pan   Wheel zoom";
                }
                drawText(renderer, controls, MARGIN, footerY + 28, 2, MUTED, layout.width - 2 * MARGIN);
            }
        }
    }

    EditorLayout makeEditorLayout(int width, int height) {
        EditorLayout layout;
        layout.width = width;
        layout.height = height;
        const int sidebarX = width - MARGIN - SIDEBAR_WIDTH;
        const int workspaceHeight = std::max(0, height - WORKSPACE_Y - FOOTER_HEIGHT);
        layout.canvas = {MARGIN, WORKSPACE_Y, std::max(0, sidebarX - 2 * MARGIN), workspaceHeight};
        const int layersHeight = std::min(workspaceHeight, std::clamp(workspaceHeight / 4, 110, 176));
        const int paletteHeight = std::max(0, workspaceHeight - layersHeight - 8);
        const int layersY = WORKSPACE_Y + workspaceHeight - layersHeight;
        const int sidebarContentX = sidebarX + SIDEBAR_INSET;
        const int actionY = layersY + layersHeight - 28;
        layout.palettePanel = {sidebarX, WORKSPACE_Y, SIDEBAR_WIDTH, paletteHeight};
        layout.layersPanel = {sidebarX, layersY, SIDEBAR_WIDTH, layersHeight};
        layout.paletteColumns = PALETTE_COLUMNS;
        layout.visiblePaletteRows = std::max(0, paletteHeight - PALETTE_TOP - PALETTE_BOTTOM) / PALETTE_CELL_SIZE;
        layout.palette = {sidebarContentX, WORKSPACE_Y + PALETTE_TOP,
                          layout.paletteColumns * PALETTE_CELL_SIZE, layout.visiblePaletteRows * PALETTE_CELL_SIZE};
        layout.solidButton = {layout.palette.x + 96, WORKSPACE_Y + 33, 96, 26};
        layout.visibleLayerRows = std::max(0, layersHeight - 65) / layout.layerRowHeight;
        layout.layerList = {sidebarContentX, layersY + 34, SIDEBAR_WIDTH - 2 * SIDEBAR_INSET,
                            layout.visibleLayerRows * layout.layerRowHeight};
        layout.addLayerButton = {sidebarContentX + 116, layersY + 8, 36, 22};
        layout.removeLayerButton = {sidebarContentX + 156, layersY + 8, 36, 22};
        layout.layerUpButton = {sidebarContentX, actionY, 32, 22};
        layout.layerDownButton = {sidebarContentX + 38, actionY, 54, 22};
        layout.layerCollisionButton = {sidebarContentX + 100, actionY, 92, 22};
        layout.moveMarkerButton = {sidebarContentX, actionY, 80, 22};
        layout.renameMarkerButton = {sidebarContentX + 88, actionY, 104, 22};
        int buttonX = MARGIN;
        const auto toolbarButton = [&buttonX](int buttonWidth, int gap = 8) {
            const SDL_Rect button{buttonX, TOOLBAR_Y, buttonWidth, TOOLBAR_HEIGHT};
            buttonX += buttonWidth + gap;
            return button;
        };
        layout.newButton = toolbarButton(58);
        layout.openButton = toolbarButton(67);
        layout.saveButton = toolbarButton(67);
        layout.saveAsButton = toolbarButton(96, 16);
        layout.undoButton = toolbarButton(66);
        layout.redoButton = toolbarButton(66, 16);
        layout.fitButton = toolbarButton(55);
        layout.gridButton = toolbarButton(62);
        layout.playButton = toolbarButton(76);
        layout.markerModeButton = toolbarButton(67);
        return layout;
    }

    int paletteTileAt(const EditorLayout& layout, const EditorViewState& state, SDL_Point position) {
        if (!state.hasDocument || state.playing || state.markerMode || !SDL_PointInRect(&position, &layout.palette)) {
            return -1;
        }
        const int column = (position.x - layout.palette.x) / PALETTE_CELL_SIZE;
        const auto row = static_cast<long long>(std::max(0, state.paletteRow)) +
                         (position.y - layout.palette.y) / PALETTE_CELL_SIZE;
        const auto tile = row * layout.paletteColumns + column;
        return tile <= state.tileCount ? static_cast<int>(tile) : -1;
    }

    void drawEditor(SDL_Renderer* renderer, SDL_Texture* tileset, const Tweny2::TilemapData& map,
                    const std::vector<Tweny2::TilemapLayer>& layers, const std::vector<Tweny2::TilemapMarker>& markers,
                    const EditorLayout& layout, const EditorViewState& state) {
        if (layout.width <= 0 || layout.height <= 0) {
            return;
        }

        SDL_RenderSetClipRect(renderer, nullptr);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        color(renderer, BACKGROUND);
        SDL_RenderClear(renderer);
        drawToolbar(renderer, layout, state);
        if (state.hasDocument) {
            drawMap(renderer, tileset, map, layers, markers, layout.canvas, state);
        } else {
            drawEmptyWorkspace(renderer, layout.canvas);
        }
        drawPalette(renderer, tileset, layout, state);
        if (state.markerMode) {
            drawMarkerPanel(renderer, markers, layout, state);
        } else {
            drawLayers(renderer, layers, layout, state);
        }
        drawStatus(renderer, map, layout, state);
    }
}
