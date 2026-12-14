#pragma once

#include <SDL2/SDL.h>
#include <cstddef>
#include <string>
#include <string_view>

namespace Tweny2Editor {
    enum class FileDialogMode {
        New, Open, SaveAs, RenameMarker, OpenScene, SaveSceneAs, SaveSceneBranch,
        SceneTransform, SceneSprite, SceneTilemap, SceneLink
    };

    struct FileDialogFields {
        std::string mapPath;
        std::string tilesetPath;
        std::string tileSize = "32";
        std::string tilesetColumns;
        std::string mapWidth = "40";
        std::string mapHeight = "24";
        std::string markerName;
        std::string sceneName;
        std::string sceneX = "0";
        std::string sceneY = "0";
        std::string sceneRotation = "0";
        std::string sceneScale = "1";
        std::string spriteOriginX = "0";
        std::string spriteOriginY = "0";
        std::string spriteRegion;
        std::string spriteFrameCount;
        std::string spriteFrameTime;
    };

    class EditorDialog {
    public:
        enum class Result { None, Submit, Cancel };

        void open(FileDialogMode mode, const FileDialogFields& defaults = {});
        void close();
        bool active() const { return m_active; }
        FileDialogMode mode() const { return m_mode; }
        const FileDialogFields& fields() const { return m_fields; }
        void setError(std::string error);

        // The caller handles the result and owns any SDL_DROPFILE payload.
        Result handleEvent(const SDL_Event& event, int windowWidth, int windowHeight);
        void draw(SDL_Renderer* renderer, int windowWidth, int windowHeight) const;

    private:
        void focus(std::size_t field);
        void insert(std::string_view text);
        void erase(bool backward);
        void moveCaret(std::size_t position, bool extend);
        Result handleKey(const SDL_KeyboardEvent& key);

        FileDialogFields m_fields;
        FileDialogMode m_mode = FileDialogMode::New;
        bool m_active = false;
        std::size_t m_focusedField = 0;
        std::size_t m_caret = 0;
        std::size_t m_anchor = 0;
        std::string m_error;
    };
}
