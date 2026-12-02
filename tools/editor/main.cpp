#include "EditorView.h"
#include "MapDocument.h"
#include "graphics/Texture.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

namespace {
    namespace fs = std::filesystem;
    using namespace Tweny2Editor;

    struct Options {
        fs::path mapPath;
        fs::path tilesetPath;
        int tileSize = 0;
        int tilesetColumns = 0;
        int newColumns = 0;
        int newRows = 0;
    };

    bool positiveInt(std::string_view text, int& value) {
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end && value > 0;
    }

    void showUsage(std::ostream& out) {
        out << "Usage: Tweny2Editor MAP TILESET TILE_SIZE [--new COLUMNS ROWS] [--tileset-columns COUNT]\n"
            << "Open an existing CSV tilemap or use --new to create one at MAP.\n"
            << "TILE_SIZE is the edge length of a tile in pixels. Columns default to the full tileset width.\n";
    }

    bool parseOptions(int argc, char** argv, Options& options) {
        if (argc < 4 || !positiveInt(argv[3], options.tileSize)) {
            return false;
        }
        options.mapPath = fs::u8path(argv[1]);
        options.tilesetPath = fs::u8path(argv[2]);

        for (int index = 4; index < argc; ++index) {
            const std::string_view flag = argv[index];
            if (flag == "--new" && options.newColumns == 0 && index + 2 < argc) {
                if (!positiveInt(argv[++index], options.newColumns) || !positiveInt(argv[++index], options.newRows)) {
                    return false;
                }
            } else if (flag == "--tileset-columns" && options.tilesetColumns == 0 && index + 1 < argc) {
                if (!positiveInt(argv[++index], options.tilesetColumns)) {
                    return false;
                }
            } else {
                return false;
            }
        }
        return !options.mapPath.empty() && !options.tilesetPath.empty();
    }

    class Editor {
    public:
        ~Editor() { m_tileset.destroy(); }

        bool init(const Options& options) {
            m_window.reset(SDL_CreateWindow("Tweny2 Tilemap Editor", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                            1200, 760, SDL_WINDOW_RESIZABLE));
            if (!m_window) {
                std::cerr << "Could not open the editor window: " << SDL_GetError() << '\n';
                return false;
            }
            SDL_SetWindowMinimumSize(m_window.get(), 800, 500);
            m_renderer.reset(SDL_CreateRenderer(m_window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
            if (!m_renderer) {
                m_renderer.reset(SDL_CreateRenderer(m_window.get(), -1, SDL_RENDERER_SOFTWARE));
            }
            if (!m_renderer) {
                std::cerr << "Could not create an editor renderer: " << SDL_GetError() << '\n';
                return false;
            }
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
            if (!m_tileset.load(m_renderer.get(), options.tilesetPath.u8string())) {
                return false;
            }

            m_view.tileSize = options.tileSize;
            const int maxColumns = m_tileset.getWidth() / options.tileSize;
            const int rows = m_tileset.getHeight() / options.tileSize;
            m_view.tilesetColumns = options.tilesetColumns == 0 ? maxColumns : options.tilesetColumns;
            if (rows <= 0 || m_view.tilesetColumns <= 0 || m_view.tilesetColumns > maxColumns ||
                m_view.tilesetColumns > (std::numeric_limits<int>::max() - 1) / rows) {
                std::cerr << "The tile size and column count must fit the tileset image.\n";
                return false;
            }
            m_view.tileCount = m_view.tilesetColumns * rows;
            m_view.selectedTile = 1;

            const int maxDimension = std::numeric_limits<int>::max() / options.tileSize;
            std::string error;
            if (options.newColumns > maxDimension || options.newRows > maxDimension) {
                std::cerr << "The map dimensions exceed the engine's pixel range.\n";
                return false;
            }
            const bool loaded = options.newColumns != 0
                ? m_document.create(options.mapPath, options.newColumns, options.newRows, error, m_view.tileCount)
                : m_document.open(options.mapPath, m_view.tileCount, maxDimension, error);
            if (!loaded) {
                std::cerr << error << '\n';
                return false;
            }

            m_view.fileName = m_document.path().filename().u8string();
            m_view.status = options.newColumns != 0 ? "New map. Save to write the CSV." : "Map opened.";
            m_view.grid = true;
            updateLayout();
            fitMap();
            SDL_GetMouseState(&m_pointer.x, &m_pointer.y);
            return true;
        }

        bool run() {
            while (m_running) {
                m_view.hoverTile = tileAt(m_pointer);
                m_view.dirty = m_document.dirty();
                m_view.canUndo = m_document.canUndo();
                m_view.canRedo = m_document.canRedo();
                drawEditor(m_renderer.get(), m_tileset.getSDLTexture(), m_document.map(), m_layout, m_view);

                SDL_Event event;
                if (SDL_WaitEvent(&event) == 0) {
                    std::cerr << "Could not read editor events: " << SDL_GetError() << '\n';
                    return false;
                }
                do {
                    handleEvent(event);
                } while (m_running && SDL_PollEvent(&event));
            }
            return true;
        }

    private:
        enum class Drag { None, Paint, Erase, Pan };

        float cellSize() const { return m_view.tileSize * m_view.zoom; }

        float limitedZoom(float zoom) const {
            return std::clamp(zoom, 4.0f / m_view.tileSize, 128.0f / m_view.tileSize);
        }

        void clampPan() {
            const float edge = 24.0f;
            const auto& map = m_document.map();
            m_view.panX = std::clamp(m_view.panX, edge - map.columns() * cellSize(), m_layout.canvas.w - edge);
            m_view.panY = std::clamp(m_view.panY, edge - map.rows() * cellSize(), m_layout.canvas.h - edge);
        }

        void updateLayout() {
            int width, height;
            SDL_GetWindowSize(m_window.get(), &width, &height);
            const auto next = makeEditorLayout(width, height);
            if (m_layout.canvas.w > 0 && m_layout.canvas.h > 0) {
                m_view.panX += (next.canvas.w - m_layout.canvas.w) * 0.5f;
                m_view.panY += (next.canvas.h - m_layout.canvas.h) * 0.5f;
            }
            m_layout = next;
            scrollPalette(0);
            clampPan();
        }

        void fitMap() {
            const auto& map = m_document.map();
            const float width = static_cast<float>(map.columns()) * m_view.tileSize;
            const float height = static_cast<float>(map.rows()) * m_view.tileSize;
            m_view.zoom = limitedZoom(std::min((m_layout.canvas.w - 48.0f) / width,
                                               (m_layout.canvas.h - 48.0f) / height));
            m_view.panX = (m_layout.canvas.w - map.columns() * cellSize()) * 0.5f;
            m_view.panY = (m_layout.canvas.h - map.rows() * cellSize()) * 0.5f;
        }

        SDL_Point tileAt(SDL_Point point) const {
            if (!SDL_PointInRect(&point, &m_layout.canvas)) {
                return {-1, -1};
            }
            const double column = (static_cast<double>(point.x - m_layout.canvas.x) - m_view.panX) / cellSize();
            const double row = (static_cast<double>(point.y - m_layout.canvas.y) - m_view.panY) / cellSize();
            if (column < 0 || row < 0 || column >= m_document.map().columns() || row >= m_document.map().rows()) {
                return {-1, -1};
            }
            return {static_cast<int>(column), static_cast<int>(row)};
        }

        void paintTo(SDL_Point tile) {
            if (tile.x < 0) {
                m_lastPainted = tile;
                return;
            }
            const int id = m_drag == Drag::Erase ? 0 : m_view.selectedTile;
            bool changed = false;
            if (m_lastPainted.x >= 0) {
                const int dx = tile.x - m_lastPainted.x;
                const int dy = tile.y - m_lastPainted.y;
                const int steps = std::max(std::abs(dx), std::abs(dy));
                for (int step = 1; step < steps; ++step) {
                    const double ratio = static_cast<double>(step) / steps;
                    changed = m_document.paint(m_lastPainted.x + static_cast<int>(std::lround(dx * ratio)),
                                               m_lastPainted.y + static_cast<int>(std::lround(dy * ratio)), id) || changed;
                }
            }
            if (m_document.paint(tile.x, tile.y, id) || changed) {
                m_view.status.clear();
            }
            m_lastPainted = tile;
        }

        void stopDrag() {
            if (m_drag == Drag::Paint || m_drag == Drag::Erase) {
                m_document.endStroke();
            }
            if (m_drag != Drag::None) {
                SDL_CaptureMouse(SDL_FALSE);
            }
            m_drag = Drag::None;
            m_dragButton = 0;
            m_lastPainted = {-1, -1};
        }

        bool save() {
            stopDrag();
            std::string error;
            if (!m_document.save(error)) {
                m_view.status = "Save failed. " + error;
                std::cerr << m_view.status << '\n';
                return false;
            }
            m_view.status = "Map saved.";
            return true;
        }

        void undo() {
            stopDrag();
            if (m_document.undo()) {
                m_view.status = "Undid brush stroke.";
            }
        }

        void redo() {
            stopDrag();
            if (m_document.redo()) {
                m_view.status = "Redid brush stroke.";
            }
        }

        void requestClose() {
            stopDrag();
            if (!m_document.dirty()) {
                m_running = false;
                return;
            }

            const SDL_MessageBoxButtonData buttons[] = {
                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Save and close"},
                {0, 2, "Discard changes"},
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
            };
            const SDL_MessageBoxData dialog = {SDL_MESSAGEBOX_WARNING, m_window.get(), "Unsaved tilemap",
                "Save the current map before closing the editor?", 3, buttons, nullptr};
            int response = 0;
            if (SDL_ShowMessageBox(&dialog, &response) != 0) {
                m_view.status = "Save the map before closing.";
            } else if (response == 2 || (response == 1 && save())) {
                m_running = false;
            }
        }

        void buttonDown(const SDL_MouseButtonEvent& button) {
            m_pointer = {button.x, button.y};
            if (m_drag != Drag::None) {
                return;
            }
            if (button.button == SDL_BUTTON_LEFT) {
                if (SDL_PointInRect(&m_pointer, &m_layout.saveButton)) {
                    save();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.undoButton)) {
                    undo();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.redoButton)) {
                    redo();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.fitButton)) {
                    fitMap();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.gridButton)) {
                    m_view.grid = !m_view.grid;
                    return;
                }
                const int tile = paletteTileAt(m_layout, m_view, m_pointer);
                if (tile >= 0) {
                    m_view.selectedTile = tile;
                    return;
                }
            }

            if (!SDL_PointInRect(&m_pointer, &m_layout.canvas)) {
                return;
            }
            const bool panWithSpace = button.button == SDL_BUTTON_LEFT && m_spaceDown;
            if (button.button == SDL_BUTTON_MIDDLE || panWithSpace) {
                m_drag = Drag::Pan;
            } else if (button.button == SDL_BUTTON_LEFT || button.button == SDL_BUTTON_RIGHT) {
                m_drag = button.button == SDL_BUTTON_LEFT ? Drag::Paint : Drag::Erase;
                m_document.beginStroke();
                paintTo(tileAt(m_pointer));
            } else {
                return;
            }
            m_dragButton = button.button;
            SDL_CaptureMouse(SDL_TRUE);
        }

        void pointerMoved(const SDL_MouseMotionEvent& motion) {
            m_pointer = {motion.x, motion.y};
            if (m_drag == Drag::Pan) {
                m_view.panX += motion.xrel;
                m_view.panY += motion.yrel;
                clampPan();
            } else if (m_drag == Drag::Paint || m_drag == Drag::Erase) {
                paintTo(tileAt(m_pointer));
            }
        }

        void scrollPalette(int steps) {
            const int rows = m_view.tileCount / m_layout.paletteColumns + 1;
            const int limit = std::max(0, rows - m_layout.visiblePaletteRows);
            m_view.paletteRow = static_cast<int>(std::clamp(static_cast<long long>(m_view.paletteRow) - steps,
                                                           0LL, static_cast<long long>(limit)));
        }

        void scroll(const SDL_MouseWheelEvent& wheel) {
            if (m_drag != Drag::None) {
                return;
            }
            const int steps = std::clamp(wheel.y, -16, 16) * (wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            if (SDL_PointInRect(&m_pointer, &m_layout.palette)) {
                scrollPalette(steps);
            } else if (SDL_PointInRect(&m_pointer, &m_layout.canvas)) {
                const float zoom = limitedZoom(m_view.zoom * std::pow(1.18f, static_cast<float>(steps)));
                const float ratio = zoom / m_view.zoom;
                const float x = static_cast<float>(m_pointer.x - m_layout.canvas.x);
                const float y = static_cast<float>(m_pointer.y - m_layout.canvas.y);
                m_view.panX = x - (x - m_view.panX) * ratio;
                m_view.panY = y - (y - m_view.panY) * ratio;
                m_view.zoom = zoom;
                clampPan();
            }
        }

        void keyDown(const SDL_KeyboardEvent& key) {
            if (key.repeat != 0) {
                return;
            }
            const bool shortcut = (key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0;
            switch (key.keysym.sym) {
                case SDLK_SPACE: m_spaceDown = true; break;
                case SDLK_ESCAPE: requestClose(); break;
                case SDLK_s: if (shortcut) { save(); } break;
                case SDLK_z:
                    if (shortcut) {
                        if ((key.keysym.mod & KMOD_SHIFT) != 0) {
                            redo();
                        } else {
                            undo();
                        }
                    }
                    break;
                case SDLK_y: if (shortcut) { redo(); } break;
                case SDLK_f: stopDrag(); fitMap(); break;
                case SDLK_g: m_view.grid = !m_view.grid; break;
            }
        }

        void handleEvent(const SDL_Event& event) {
            switch (event.type) {
                case SDL_QUIT: requestClose(); break;
                case SDL_MOUSEBUTTONDOWN: buttonDown(event.button); break;
                case SDL_MOUSEBUTTONUP:
                    m_pointer = {event.button.x, event.button.y};
                    if (event.button.button == m_dragButton) {
                        if (m_drag == Drag::Paint || m_drag == Drag::Erase) {
                            paintTo(tileAt(m_pointer));
                        }
                        stopDrag();
                    }
                    break;
                case SDL_MOUSEMOTION: pointerMoved(event.motion); break;
                case SDL_MOUSEWHEEL: scroll(event.wheel); break;
                case SDL_KEYDOWN: keyDown(event.key); break;
                case SDL_KEYUP:
                    if (event.key.keysym.sym == SDLK_SPACE) {
                        m_spaceDown = false;
                    }
                    break;
                case SDL_WINDOWEVENT:
                    if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                        stopDrag();
                        updateLayout();
                    } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                        stopDrag();
                        m_spaceDown = false;
                    }
                    break;
            }
        }

        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> m_window{nullptr, SDL_DestroyWindow};
        std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> m_renderer{nullptr, SDL_DestroyRenderer};
        Tweny2::Texture m_tileset;
        MapDocument m_document;
        EditorLayout m_layout{};
        EditorViewState m_view{};
        SDL_Point m_pointer{};
        SDL_Point m_lastPainted{-1, -1};
        Drag m_drag = Drag::None;
        Uint8 m_dragButton = 0;
        bool m_spaceDown = false;
        bool m_running = true;
    };
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        showUsage(std::cout);
        return 0;
    }

    Options options;
    try {
        if (!parseOptions(argc, argv, options)) {
            showUsage(std::cerr);
            return 1;
        }
    } catch (const std::filesystem::filesystem_error& error) {
        std::cerr << "Invalid editor path: " << error.what() << '\n';
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "Could not start SDL video: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }
    int status;
    {
        Editor editor;
        status = editor.init(options) && editor.run() ? 0 : 1;
    }
    SDL_Quit();
    return status;
}
