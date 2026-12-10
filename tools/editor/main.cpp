#include "EditorDialog.h"
#include "EditorView.h"
#include "MapDocument.h"
#include "Playtest.h"
#include "graphics/Texture.h"
#include "graphics/TilemapAsset.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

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
        if (text.empty()) {
            return false;
        }
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end && value > 0;
    }

    void showUsage(std::ostream& out) {
        out << "Run Tweny2Editor without arguments to create or open a map in the editor.\n"
            << "Open a native map with Tweny2Editor MAP.tweny2map.\n"
            << "Usage: Tweny2Editor MAP TILESET TILE_SIZE [--new COLUMNS ROWS] [--tileset-columns COUNT]\n"
            << "TILE_SIZE is the edge length of a tile in pixels. Columns default to the full tileset width.\n";
    }

    bool parseOptions(int argc, char** argv, Options& options) {
        if (argc == 2) {
            options.mapPath = fs::u8path(argv[1]);
            return Tweny2::isTilemapAssetPath(options.mapPath);
        }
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

    fs::path dialogPath(std::string_view text) {
        // File managers may include enclosing quotes when copying paths.
        if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
            text = text.substr(1, text.size() - 2);
        }
        return fs::u8path(text);
    }

    struct ReleaseTexture {
        void operator()(Tweny2::Texture* texture) const {
            texture->destroy();
            delete texture;
        }
    };

    template <class Item>
    std::string nextNumberedName(std::string_view prefix, const std::vector<Item>& items, std::size_t number) {
        std::string name;
        do {
            name = std::string(prefix) + " " + std::to_string(number++);
        } while (std::any_of(items.begin(), items.end(), [&](const auto& item) { return item.name == name; }));
        return name;
    }

    class Editor {
    public:
        ~Editor() { m_dialog.close(); }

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
            updateLayout();
            SDL_GetMouseState(&m_pointer.x, &m_pointer.y);
            if (options.mapPath.empty()) {
                return true;
            }
            std::string error;
            if (!loadDocument(options, error)) {
                std::cerr << error << '\n';
                return false;
            }
            return true;
        }

        bool run() {
            while (m_running) {
                m_view.hoverTile = m_view.playing ? SDL_Point{-1, -1} : tileAt(m_pointer);
                m_view.dirty = m_document.dirty();
                m_view.canUndo = m_document.canUndo();
                m_view.canRedo = m_document.canRedo();
                auto* texture = m_tileset ? m_tileset->getSDLTexture() : nullptr;
                if (m_view.playing) {
                    updatePlaytest();
                    auto preview = m_view;
                    preview.zoom = m_playtest.zoom();
                    preview.panX = m_playtest.panX();
                    preview.panY = m_playtest.panY();
                    preview.playtestBody = m_playtest.body();
                    drawEditor(m_renderer.get(), texture, m_document.map(), m_document.layers(), m_document.markers(),
                               m_layout, preview);
                } else {
                    drawEditor(m_renderer.get(), texture, m_document.map(), m_document.layers(), m_document.markers(),
                               m_layout, m_view);
                }
                m_dialog.draw(m_renderer.get(), m_layout.width, m_layout.height);
                SDL_RenderPresent(m_renderer.get());

                SDL_Event event;
                if (m_view.playing) {
                    const double frameMilliseconds = secondsSincePlayTick(SDL_GetPerformanceCounter()) * 1000.0;
                    const int wait = static_cast<int>(std::clamp(16.0 - frameMilliseconds, 0.0, 16.0));
                    if (SDL_WaitEventTimeout(&event, wait) == 0) {
                        continue;
                    }
                } else if (SDL_WaitEvent(&event) == 0) {
                    std::cerr << "Could not read editor events: " << SDL_GetError() << '\n';
                    return false;
                }
                do {
                    handleEvent(event);
                    if (event.type == SDL_DROPFILE || event.type == SDL_DROPTEXT) {
                        SDL_free(event.drop.file);
                    }
                } while (m_running && SDL_PollEvent(&event));
            }
            return true;
        }

    private:
        enum class Drag { None, Paint, Erase, Pan };

        bool loadDocument(const Options& options, std::string& error) {
            const bool creating = options.newColumns != 0;
            const bool useSavedSettings = !creating && Tweny2::isTilemapAssetPath(options.mapPath);
            MapDocument document;
            Tweny2::TilemapSettings settings;
            if (useSavedSettings) {
                if (!document.openNative(options.mapPath, error)) {
                    return false;
                }
                settings = document.settings();
            } else {
                std::error_code pathError;
                settings.tilesetPath = fs::absolute(options.tilesetPath, pathError);
                if (pathError) {
                    error = "Unable to resolve the tileset path. " + pathError.message();
                    return false;
                }
                settings.tileSize = options.tileSize;
                settings.tilesetColumns = options.tilesetColumns;
            }
            std::unique_ptr<Tweny2::Texture, ReleaseTexture> tileset(new Tweny2::Texture);
            if (!tileset->load(m_renderer.get(), settings.tilesetPath.u8string())) {
                error = "Unable to load the tileset. " + std::string(SDL_GetError());
                return false;
            }

            const int maxColumns = tileset->getWidth() / settings.tileSize;
            const int rows = tileset->getHeight() / settings.tileSize;
            const int columns = settings.tilesetColumns == 0 ? maxColumns : settings.tilesetColumns;
            if (rows <= 0 || columns <= 0 || columns > maxColumns || columns > (std::numeric_limits<int>::max() - 1) / rows) {
                error = "The tile size and column count must fit the tileset image.";
                return false;
            }

            const int maxDimension = std::numeric_limits<int>::max() / settings.tileSize;
            if (options.newColumns > maxDimension || options.newRows > maxDimension) {
                error = "The map dimensions exceed the engine's pixel range.";
                return false;
            }
            const int tileCount = columns * rows;
            bool loaded;
            if (creating) {
                loaded = document.create(options.mapPath, options.newColumns, options.newRows, error, tileCount);
            } else if (useSavedSettings) {
                loaded = document.setTileLimit(tileCount, error);
            } else {
                loaded = document.open(options.mapPath, tileCount, maxDimension, error);
            }
            if (!loaded) {
                return false;
            }
            const int tileSize = settings.tileSize;
            const int userColumns = settings.tilesetColumns;
            if (!useSavedSettings) {
                settings.tilesetColumns = columns;
                document.setSettings(std::move(settings));
            }

            auto fileName = document.path().filename().u8string();
            m_document = std::move(document);
            m_tileset = std::move(tileset);
            m_tilesetColumnOverride = userColumns;
            m_view.hasDocument = true;
            m_view.tileSize = tileSize;
            m_view.tilesetColumns = columns;
            m_view.tileCount = tileCount;
            m_view.selectedTile = 1;
            m_view.paletteRow = 0;
            m_view.layerRow = 0;
            m_view.markerRow = 0;
            m_view.markerPlacement = MarkerPlacement::None;
            syncSidebar(true);
            m_view.solidTiles = m_document.settings().solidTiles;
            m_view.fileName = std::move(fileName);
            m_view.status = creating ? "New map. Save to write the CSV." : "Map opened.";
            fitMap();
            return true;
        }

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
            syncSidebar(true);
            if (m_view.hasDocument) {
                clampPan();
            }
            if (m_view.playing) {
                m_playtest.setViewport(m_layout.canvas);
            }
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
            if (!m_view.hasDocument || !SDL_PointInRect(&point, &m_layout.canvas)) {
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

        void toggleSolid() {
            const int tile = m_view.selectedTile;
            if (tile <= 0) {
                return;
            }
            auto& solidTiles = m_view.solidTiles;
            const auto entry = std::find(solidTiles.begin(), solidTiles.end(), tile);
            if (entry == solidTiles.end()) {
                solidTiles.push_back(tile);
                m_view.status = "Tile " + std::to_string(tile) + " marked solid.";
            } else {
                solidTiles.erase(entry);
                m_view.status = "Tile " + std::to_string(tile) + " marked walkable.";
            }
            m_document.setSolidTiles(solidTiles);
        }

        void startPlaytest() {
            if (!m_view.hasDocument) {
                return;
            }
            stopDrag();
            m_spaceDown = false;
            SDL_GetMouseState(&m_pointer.x, &m_pointer.y);
            SDL_Point preferred = tileAt(m_pointer);
            if (m_view.markerMode && m_document.activeMarker()) {
                const auto& marker = m_document.markers()[*m_document.activeMarker()];
                preferred = {marker.column, marker.row};
            }
            m_view.markerPlacement = MarkerPlacement::None;
            std::string error;
            if (!m_playtest.start(m_document.map(), m_view.tileSize, m_view.solidTiles, preferred,
                                  m_layout.canvas, error, m_document.layers())) {
                m_view.status = std::move(error);
                return;
            }
            m_view.playing = true;
            m_view.status.clear();
            m_lastPlayTick = SDL_GetPerformanceCounter();
        }

        void stopPlaytest() {
            m_view.playing = false;
            m_playtest = {};
            m_view.status = "Playtest stopped.";
        }

        double secondsSincePlayTick(Uint64 now) const {
            return static_cast<double>(now - m_lastPlayTick) / SDL_GetPerformanceFrequency();
        }

        void updatePlaytest() {
            const auto now = SDL_GetPerformanceCounter();
            const auto elapsed = secondsSincePlayTick(now);
            m_lastPlayTick = now;
            float moveX = 0.0f;
            float moveY = 0.0f;
            if (SDL_GetKeyboardFocus() == m_window.get()) {
                const auto* keys = SDL_GetKeyboardState(nullptr);
                const bool right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
                const bool left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
                const bool down = keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN];
                const bool up = keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP];
                moveX = static_cast<float>(right - left);
                moveY = static_cast<float>(down - up);
            }
            m_playtest.step(moveX, moveY, static_cast<float>(elapsed));
        }

        bool save(bool offerNativeSaveAs = false) {
            stopDrag();
            if (!m_view.hasDocument) {
                return false;
            }
            if (offerNativeSaveAs && !m_document.nativeFormat() && m_document.requiresNativeFormat()) {
                startDialog(FileDialogMode::SaveAs);
                return false;
            }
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
                m_view.markerPlacement = MarkerPlacement::None;
                syncSidebar(true);
                m_view.status = "Undid last edit.";
            }
        }

        void redo() {
            stopDrag();
            if (m_document.redo()) {
                m_view.markerPlacement = MarkerPlacement::None;
                syncSidebar(true);
                m_view.status = "Redid last edit.";
            }
        }

        bool confirmLeave(const char* message, const char* saveLabel) {
            stopDrag();
            if (!m_view.hasDocument || !m_document.dirty()) {
                return true;
            }

            const SDL_MessageBoxButtonData buttons[] = {
                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, saveLabel},
                {0, 2, "Discard changes"},
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
            };
            const SDL_MessageBoxData dialog = {SDL_MESSAGEBOX_WARNING, m_window.get(), "Unsaved tilemap",
                message, 3, buttons, nullptr};
            int response = 0;
            if (SDL_ShowMessageBox(&dialog, &response) != 0) {
                m_view.status = "Save the current map before continuing.";
                if (m_dialog.active()) {
                    m_dialog.setError(m_view.status);
                }
                return false;
            }
            if (response == 1) {
                const bool saved = save();
                if (!saved && m_dialog.active()) {
                    m_dialog.setError(m_view.status);
                }
                return saved;
            }
            return response == 2;
        }

        void requestClose() {
            if (confirmLeave("Save the current map before closing the editor?", "Save and close")) {
                m_running = false;
            }
        }

        void startDialog(FileDialogMode mode) {
            if (mode == FileDialogMode::SaveAs && !m_view.hasDocument) {
                return;
            }
            stopDrag();
            m_spaceDown = false;
            m_view.markerPlacement = MarkerPlacement::None;
            FileDialogFields fields;
            if (m_view.hasDocument) {
                fields.tilesetPath = m_document.settings().tilesetPath.u8string();
                fields.tileSize = std::to_string(m_view.tileSize);
                if (m_tilesetColumnOverride > 0) {
                    fields.tilesetColumns = std::to_string(m_tilesetColumnOverride);
                }
                if (mode == FileDialogMode::SaveAs) {
                    const auto& original = m_document.path();
                    auto copy = original.stem();
                    copy += "-copy";
                    copy += ".tweny2map";
                    fields.mapPath = (original.parent_path() / copy).u8string();
                }
            }
            m_dialog.open(mode, fields);
        }

        bool confirmOverwrite(const fs::path& path) {
            const SDL_MessageBoxButtonData buttons[] = {
                {0, 1, "Replace file"},
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Cancel"},
            };
            const std::string message = "Replace the existing file?\n" + path.u8string();
            const SDL_MessageBoxData dialog = {SDL_MESSAGEBOX_WARNING, m_window.get(), "Replace tilemap",
                message.c_str(), 2, buttons, nullptr};
            int response = 0;
            if (SDL_ShowMessageBox(&dialog, &response) != 0) {
                m_dialog.setError("Unable to confirm replacing the existing file. Choose a new path.");
                return false;
            }
            return response == 1;
        }

        void saveAs(const fs::path& path) {
            std::error_code fileError;
            const auto destination = fs::symlink_status(path, fileError);
            if (fileError && fileError != std::errc::no_such_file_or_directory) {
                m_dialog.setError("Unable to check the destination. " + fileError.message());
                return;
            }
            auto mode = Tweny2::TilemapSaveMode::CreateNew;
            if (fs::exists(destination)) {
                if (!confirmOverwrite(path)) {
                    return;
                }
                mode = Tweny2::TilemapSaveMode::Replace;
            }
            const bool exporting = m_document.requiresNativeFormat() && !Tweny2::isTilemapAssetPath(path);
            std::string error;
            if (!m_document.saveAs(path, error, mode)) {
                m_dialog.setError(error);
                return;
            }
            m_view.fileName = m_document.path().filename().u8string();
            m_view.status = exporting ? "Flattened CSV exported." : "Map saved.";
            m_dialog.close();
        }

        void submitDialog() {
            const auto& fields = m_dialog.fields();
            if (m_dialog.mode() == FileDialogMode::RenameMarker) {
                std::string error;
                if (m_document.renameActiveMarker(fields.markerName, error)) {
                    syncSidebar(true);
                    m_view.status = "Marker renamed.";
                    m_dialog.close();
                } else {
                    m_dialog.setError(std::move(error));
                }
                return;
            }
            try {
                auto mapPath = dialogPath(fields.mapPath);
                if (mapPath.empty()) {
                    m_dialog.setError("Enter a path for the map file.");
                    return;
                }
                if (m_dialog.mode() == FileDialogMode::SaveAs) {
                    saveAs(mapPath);
                    return;
                }

                Options options;
                options.mapPath = std::move(mapPath);
                const bool useSavedSettings = m_dialog.mode() == FileDialogMode::Open &&
                                              Tweny2::isTilemapAssetPath(options.mapPath);
                if (!useSavedSettings) {
                    options.tilesetPath = dialogPath(fields.tilesetPath);
                    if (options.tilesetPath.empty() || !positiveInt(fields.tileSize, options.tileSize)) {
                        m_dialog.setError("Enter a tileset image path and a positive tile size.");
                        return;
                    }
                    if (!fields.tilesetColumns.empty() && !positiveInt(fields.tilesetColumns, options.tilesetColumns)) {
                        m_dialog.setError("Enter a positive atlas column count or leave it empty for automatic.");
                        return;
                    }
                }
                if (m_dialog.mode() == FileDialogMode::New &&
                    (!positiveInt(fields.mapWidth, options.newColumns) || !positiveInt(fields.mapHeight, options.newRows))) {
                    m_dialog.setError("Enter a positive width and height in tiles.");
                    return;
                }
                if (!confirmLeave("Save the current map before switching maps?", "Save and switch")) {
                    return;
                }
                std::string error;
                if (!loadDocument(options, error)) {
                    m_dialog.setError(error);
                    return;
                }
                m_dialog.close();
            } catch (const fs::filesystem_error& error) {
                m_dialog.setError("Unable to use the selected path. " + std::string(error.what()));
            }
        }

        std::size_t lastSidebarRow(std::size_t count) const {
            const auto visible = static_cast<std::size_t>(m_layout.visibleLayerRows);
            return count > visible ? count - visible : 0;
        }

        void syncSidebarRow(std::size_t& offset, std::size_t count, std::optional<std::size_t> activeRow,
                            bool revealActive) {
            offset = std::min(offset, lastSidebarRow(count));
            if (revealActive && activeRow && m_layout.visibleLayerRows > 0) {
                const auto visible = static_cast<std::size_t>(m_layout.visibleLayerRows);
                if (*activeRow < offset) {
                    offset = *activeRow;
                } else if (*activeRow - offset >= visible) {
                    offset = *activeRow - visible + 1;
                }
            }
        }

        void syncSidebar(bool revealActive) {
            m_view.activeLayer = m_document.activeLayer();
            m_view.activeMarker = m_document.activeMarker();
            // UI order starts at the topmost layer. Document order starts at the base.
            const auto overlays = m_document.layers().size();
            syncSidebarRow(m_view.layerRow, overlays + 1, overlays - m_view.activeLayer, revealActive);
            syncSidebarRow(m_view.markerRow, m_document.markers().size(), m_view.activeMarker, revealActive);
        }

        void scrollSidebar(int steps) {
            auto& offset = m_view.markerMode ? m_view.markerRow : m_view.layerRow;
            const auto count = m_view.markerMode ? m_document.markers().size() : m_document.layers().size() + 1;
            if (steps > 0) {
                offset -= std::min(offset, static_cast<std::size_t>(steps));
            } else {
                offset += std::min(lastSidebarRow(count) - offset, static_cast<std::size_t>(-steps));
            }
        }

        void addLayer() {
            const auto& layers = m_document.layers();
            const auto name = nextNumberedName("Layer", layers, layers.size() + 2);
            std::string error;
            m_view.status = m_document.addLayer(name, error) ? "Added " + name + "." : std::move(error);
        }

        void layerClick(SDL_Point point) {
            if (SDL_PointInRect(&point, &m_layout.addLayerButton)) {
                addLayer();
            } else if (SDL_PointInRect(&point, &m_layout.removeLayerButton)) {
                if (m_document.removeActiveLayer()) {
                    m_view.status = "Layer removed.";
                }
            } else if (SDL_PointInRect(&point, &m_layout.layerUpButton)) {
                m_document.moveActiveLayer(1);
            } else if (SDL_PointInRect(&point, &m_layout.layerDownButton)) {
                m_document.moveActiveLayer(-1);
            } else if (SDL_PointInRect(&point, &m_layout.layerCollisionButton)) {
                if (m_document.toggleActiveLayerCollision()) {
                    const auto& layer = m_document.layers()[m_document.activeLayer() - 1];
                    m_view.status = layer.collidable ? "Layer collision enabled." : "Layer collision disabled.";
                }
            } else if (SDL_PointInRect(&point, &m_layout.layerList)) {
                const auto row = m_view.layerRow + static_cast<std::size_t>((point.y - m_layout.layerList.y) / m_layout.layerRowHeight);
                if (row <= m_document.layers().size()) {
                    m_document.selectLayer(m_document.layers().size() - row);
                }
            }
            syncSidebar(true);
        }

        void toggleMarkerMode() {
            if (!m_view.hasDocument) {
                return;
            }
            stopDrag();
            m_view.markerMode = !m_view.markerMode;
            m_view.markerPlacement = MarkerPlacement::None;
            m_view.status.clear();
            syncSidebar(true);
        }

        void removeMarker() {
            m_view.markerPlacement = MarkerPlacement::None;
            if (m_document.removeActiveMarker()) {
                m_view.status = "Marker removed.";
                syncSidebar(true);
            }
        }

        void renameMarker() {
            if (const auto marker = m_document.activeMarker()) {
                FileDialogFields fields;
                fields.markerName = m_document.markers()[*marker].name;
                m_view.markerPlacement = MarkerPlacement::None;
                m_dialog.open(FileDialogMode::RenameMarker, fields);
            }
        }

        void markerPanelClick(SDL_Point point) {
            if (SDL_PointInRect(&point, &m_layout.addLayerButton)) {
                m_view.markerPlacement = MarkerPlacement::Add;
                m_view.status = "Click a tile to place the new marker.";
            } else if (SDL_PointInRect(&point, &m_layout.removeLayerButton)) {
                removeMarker();
            } else if (SDL_PointInRect(&point, &m_layout.moveMarkerButton)) {
                if (m_document.activeMarker()) {
                    m_view.markerPlacement = MarkerPlacement::Move;
                    m_view.status = "Click the destination tile.";
                }
            } else if (SDL_PointInRect(&point, &m_layout.renameMarkerButton)) {
                renameMarker();
            } else if (SDL_PointInRect(&point, &m_layout.layerList)) {
                const auto row = m_view.markerRow + static_cast<std::size_t>((point.y - m_layout.layerList.y) / m_layout.layerRowHeight);
                if (m_document.selectMarker(row)) {
                    m_view.markerPlacement = MarkerPlacement::None;
                    m_view.status.clear();
                    syncSidebar(true);
                }
            }
        }

        void placeOrSelectMarker(SDL_Point tile) {
            if (tile.x < 0 || tile.y < 0) {
                return;
            }
            const auto placement = m_view.markerPlacement;
            m_view.markerPlacement = MarkerPlacement::None;
            if (placement == MarkerPlacement::Move) {
                if (m_document.moveActiveMarker(tile.x, tile.y)) {
                    m_view.status = "Marker moved.";
                } else {
                    m_view.status.clear();
                }
                return;
            }

            const auto& markers = m_document.markers();
            if (placement == MarkerPlacement::None) {
                const auto hit = [&](const auto& marker) { return marker.column == tile.x && marker.row == tile.y; };
                const auto active = m_document.activeMarker();
                if (active && hit(markers[*active])) {
                    return;
                }
                const auto marker = std::find_if(markers.begin(), markers.end(), hit);
                if (marker != markers.end()) {
                    m_document.selectMarker(static_cast<std::size_t>(marker - markers.begin()));
                    m_view.status.clear();
                    syncSidebar(true);
                    return;
                }
            }
            const auto name = nextNumberedName("Marker", markers, 1);
            std::string error;
            m_view.status = m_document.addMarker(name, tile.x, tile.y, error) ? "Added " + name + "." : std::move(error);
            syncSidebar(true);
        }

        void buttonDown(const SDL_MouseButtonEvent& button) {
            m_pointer = {button.x, button.y};
            if (m_drag != Drag::None) {
                return;
            }
            if (button.button == SDL_BUTTON_LEFT) {
                if (SDL_PointInRect(&m_pointer, &m_layout.markerModeButton)) {
                    toggleMarkerMode();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.playButton)) {
                    startPlaytest();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.newButton)) {
                    startDialog(FileDialogMode::New);
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.openButton)) {
                    startDialog(FileDialogMode::Open);
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.saveAsButton)) {
                    startDialog(FileDialogMode::SaveAs);
                    return;
                }
            }
            if (!m_view.hasDocument) {
                return;
            }
            if (button.button == SDL_BUTTON_LEFT) {
                if (SDL_PointInRect(&m_pointer, &m_layout.layersPanel)) {
                    if (m_view.markerMode) {
                        markerPanelClick(m_pointer);
                    } else {
                        layerClick(m_pointer);
                    }
                    return;
                }
                if (!m_view.markerMode && SDL_PointInRect(&m_pointer, &m_layout.solidButton)) {
                    toggleSolid();
                    return;
                }
                if (SDL_PointInRect(&m_pointer, &m_layout.saveButton)) {
                    save(true);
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
            } else if (m_view.markerMode) {
                if (button.button == SDL_BUTTON_LEFT) {
                    placeOrSelectMarker(tileAt(m_pointer));
                }
                return;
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
            if (!m_view.hasDocument || m_drag != Drag::None) {
                return;
            }
            const int steps = std::clamp(wheel.y, -16, 16) * (wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            if (SDL_PointInRect(&m_pointer, &m_layout.layersPanel)) {
                scrollSidebar(steps);
            } else if (SDL_PointInRect(&m_pointer, &m_layout.palettePanel)) {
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
            if (shortcut && key.keysym.sym == SDLK_n) {
                startDialog(FileDialogMode::New);
                return;
            }
            if (shortcut && key.keysym.sym == SDLK_o) {
                startDialog(FileDialogMode::Open);
                return;
            }
            if (key.keysym.sym == SDLK_ESCAPE) {
                if (m_view.markerPlacement != MarkerPlacement::None) {
                    m_view.markerPlacement = MarkerPlacement::None;
                    m_view.status.clear();
                } else {
                    requestClose();
                }
                return;
            }
            if (!m_view.hasDocument) {
                return;
            }
            switch (key.keysym.sym) {
                case SDLK_SPACE: m_spaceDown = true; break;
                case SDLK_s:
                    if (shortcut) {
                        if ((key.keysym.mod & KMOD_SHIFT) != 0) {
                            startDialog(FileDialogMode::SaveAs);
                        } else {
                            save(true);
                        }
                    }
                    break;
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
                case SDLK_m: if (!shortcut) { toggleMarkerMode(); } break;
                case SDLK_DELETE: if (m_view.markerMode) { removeMarker(); } break;
                case SDLK_F5: startPlaytest(); break;
                case SDLK_f: stopDrag(); fitMap(); break;
                case SDLK_g: m_view.grid = !m_view.grid; break;
            }
        }

        void handleEvent(const SDL_Event& event) {
            if (event.type == SDL_QUIT) {
                requestClose();
                return;
            }
            if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    stopDrag();
                    updateLayout();
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    stopDrag();
                    m_spaceDown = false;
                }
            }
            if (m_view.playing) {
                if (event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
                    (event.key.keysym.sym == SDLK_ESCAPE || event.key.keysym.sym == SDLK_F5)) {
                    stopPlaytest();
                } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                    m_pointer = {event.button.x, event.button.y};
                    if (SDL_PointInRect(&m_pointer, &m_layout.playButton)) {
                        stopPlaytest();
                    }
                } else if (event.type == SDL_MOUSEMOTION) {
                    m_pointer = {event.motion.x, event.motion.y};
                }
                return;
            }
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
            }
        }

        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> m_window{nullptr, SDL_DestroyWindow};
        std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> m_renderer{nullptr, SDL_DestroyRenderer};
        std::unique_ptr<Tweny2::Texture, ReleaseTexture> m_tileset;
        int m_tilesetColumnOverride = 0;
        MapDocument m_document;
        EditorDialog m_dialog;
        Playtest m_playtest;
        EditorLayout m_layout{};
        EditorViewState m_view{};
        SDL_Point m_pointer{};
        SDL_Point m_lastPainted{-1, -1};
        Drag m_drag = Drag::None;
        Uint8 m_dragButton = 0;
        Uint64 m_lastPlayTick = 0;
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
        if (argc > 1 && !parseOptions(argc, argv, options)) {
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
