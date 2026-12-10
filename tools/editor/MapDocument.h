#pragma once

#include "graphics/TilemapAsset.h"

#include <cstddef>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace Tweny2Editor {
    class MapDocument {
    public:
        bool open(const std::filesystem::path& path, int maxTileId, int maxDimension, std::string& error);
        bool openNative(const std::filesystem::path& path, std::string& error);
        bool create(const std::filesystem::path& path, int columns, int rows, std::string& error,
                    int maxTileId = std::numeric_limits<int>::max());
        bool save(std::string& error);
        bool saveAs(const std::filesystem::path& path, std::string& error,
                    Tweny2::TilemapSaveMode mode = Tweny2::TilemapSaveMode::CreateNew);
        bool setTileLimit(int maxTileId, std::string& error);

        const Tweny2::TilemapSettings& settings() const { return m_settings; }
        void setSettings(Tweny2::TilemapSettings settings);
        void setSolidTiles(std::vector<int> solidTiles);

        const Tweny2::TilemapData& map() const { return m_map; }
        const std::vector<Tweny2::TilemapLayer>& layers() const { return m_layers; }
        std::size_t activeLayer() const { return m_activeLayer; }
        bool selectLayer(std::size_t layer);
        bool addLayer(std::string name, std::string& error);
        bool removeActiveLayer();
        bool moveActiveLayer(int step);
        bool toggleActiveLayerCollision();

        const std::vector<Tweny2::TilemapMarker>& markers() const { return m_markers; }
        std::optional<std::size_t> activeMarker() const { return m_activeMarker; }
        bool selectMarker(std::size_t marker);
        bool addMarker(std::string name, int col, int row, std::string& error);
        bool moveActiveMarker(int col, int row);
        bool renameActiveMarker(std::string name, std::string& error);
        bool removeActiveMarker();

        const std::filesystem::path& path() const { return m_path; }
        bool nativeFormat() const { return m_native; }
        bool requiresNativeFormat() const { return !m_layers.empty() || !m_markers.empty(); }
        bool dirty() const;

        // Group changes between these calls into one undo step. A standalone paint is one step.
        void beginStroke();
        bool paint(int col, int row, int id);
        void endStroke();

        bool canUndo() const;
        bool canRedo() const;
        bool undo();
        bool redo();

    private:
        struct TileChange {
            int before;
            int after;
        };

        using Stroke = std::map<std::pair<int, int>, TileChange>;

        struct BrushEdit {
            std::size_t layer;
            Stroke changes;
        };

        // A missing layer lives in this history entry until the edit restores it.
        struct LayerPresenceEdit {
            std::size_t layer;
            std::size_t selectionWithoutLayer;
            bool added;
            std::optional<Tweny2::TilemapLayer> detached;
        };

        struct LayerMoveEdit {
            std::size_t from;
            std::size_t to;
        };

        struct LayerCollisionEdit {
            std::size_t layer;
        };

        struct MarkerPresenceEdit {
            std::size_t marker;
            std::optional<std::size_t> selectionWithoutMarker;
            bool added;
            std::optional<Tweny2::TilemapMarker> detached;
        };

        struct MarkerMoveEdit {
            std::size_t marker;
            int column;
            int row;
        };

        struct MarkerNameEdit {
            std::size_t marker;
            std::string name;
        };

        using Edit = std::variant<BrushEdit, LayerPresenceEdit, LayerMoveEdit, LayerCollisionEdit,
                                  MarkerPresenceEdit, MarkerMoveEdit, MarkerNameEdit>;

        void resetHistory(bool hasSavedFile);
        void reserveHistorySlot();
        Edit& recordEdit(Edit edit);
        void performEdit(Edit edit);
        void apply(Edit& edit, bool forward);
        void apply(BrushEdit& edit, bool forward);
        void apply(LayerPresenceEdit& edit, bool forward);
        void apply(LayerMoveEdit& edit, bool forward);
        void apply(LayerCollisionEdit& edit, bool forward);
        void apply(MarkerPresenceEdit& edit, bool forward);
        void apply(MarkerMoveEdit& edit, bool forward);
        void apply(MarkerNameEdit& edit, bool forward);
        bool markerInBounds(int col, int row) const;
        bool validMarkerName(const std::string& name, std::optional<std::size_t> except, std::string& error) const;
        Tweny2::TilemapData& gridAt(std::size_t layer);
        bool saveRevision(const std::filesystem::path& path, bool native, std::string& error,
                          Tweny2::TilemapSaveMode mode);
        bool exportCsv(const std::filesystem::path& path, std::string& error, Tweny2::TilemapSaveMode mode) const;

        Tweny2::TilemapData m_map;
        std::vector<Tweny2::TilemapLayer> m_layers;
        std::size_t m_activeLayer = 0;
        std::vector<Tweny2::TilemapMarker> m_markers;
        std::optional<std::size_t> m_activeMarker;
        std::filesystem::path m_path;
        Tweny2::TilemapSettings m_settings;
        std::optional<Tweny2::TilemapSettings> m_savedSettings;
        int m_maxTileId = 0;
        bool m_native = false;
        bool m_newFile = false;
        bool m_strokeActive = false;
        Stroke m_stroke;
        std::vector<Edit> m_history;
        std::size_t m_position = 0;
        std::optional<std::size_t> m_savedPosition = 0;
    };
}
