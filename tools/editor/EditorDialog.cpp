#include "EditorDialog.h"
#include "EditorView.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace Tweny2Editor {
    namespace {
        constexpr int FIELD_HEIGHT = 35;
        constexpr int FIELD_STEP = 58;
        constexpr int FIELD_TOP = 82;
        constexpr int PANEL_PADDING = 22;
        constexpr int FIELD_PADDING = 10;
        constexpr int TEXT_SCALE = 2;
        constexpr int TEXT_ADVANCE = 6 * TEXT_SCALE;

        constexpr SDL_Color PANEL{23, 33, 47, 255};
        constexpr SDL_Color FIELD{13, 20, 29, 255};
        constexpr SDL_Color BORDER{51, 69, 89, 255};
        constexpr SDL_Color TEXT{235, 243, 251, 255};
        constexpr SDL_Color MUTED{154, 174, 195, 255};
        constexpr SDL_Color ACCENT{119, 227, 207, 255};
        constexpr SDL_Color SELECTION{39, 81, 83, 255};
        constexpr SDL_Color ERROR{255, 195, 121, 255};

        enum class FieldKind { Path, Number, Text };

        struct FieldSpec {
            std::string FileDialogFields::* value;
            std::string_view label;
            std::string_view placeholder;
            int row;
            int half;
            FieldKind kind;
        };

        constexpr FieldSpec MAP_FIELDS[] = {
            {&FileDialogFields::mapPath, "Map file path", "maps/level.tweny2map", 0, -1, FieldKind::Path},
            {&FileDialogFields::tilesetPath, "Tileset image path", "assets/tileset.png", 1, -1, FieldKind::Path},
            {&FileDialogFields::tileSize, "Tile size (px)", "32", 2, 0, FieldKind::Number},
            {&FileDialogFields::tilesetColumns, "Tileset columns", "Auto", 2, 1, FieldKind::Number},
            {&FileDialogFields::mapWidth, "Map columns", "40", 3, 0, FieldKind::Number},
            {&FileDialogFields::mapHeight, "Map rows", "24", 3, 1, FieldKind::Number},
        };
        constexpr FieldSpec MARKER_FIELDS[] = {
            {&FileDialogFields::markerName, "Marker name", "", 0, -1, FieldKind::Text},
        };
        constexpr FieldSpec SCENE_PATH_FIELDS[] = {
            {&FileDialogFields::mapPath, "Scene file path", "scenes/room.tweny2scene", 0, -1, FieldKind::Path},
        };
        constexpr FieldSpec SCENE_TRANSFORM_FIELDS[] = {
            {&FileDialogFields::sceneName, "Node name", "", 0, -1, FieldKind::Text},
            {&FileDialogFields::sceneX, "Local X", "0", 1, 0, FieldKind::Text},
            {&FileDialogFields::sceneY, "Local Y", "0", 1, 1, FieldKind::Text},
            {&FileDialogFields::sceneRotation, "Rotation (degrees)", "0", 2, 0, FieldKind::Text},
            {&FileDialogFields::sceneScale, "Uniform scale", "1", 2, 1, FieldKind::Text},
        };
        constexpr FieldSpec SCENE_SPRITE_FIELDS[] = {
            {&FileDialogFields::tilesetPath, "Texture image path", "assets/sprite.png", 0, -1, FieldKind::Path},
            {&FileDialogFields::spriteOriginX, "Origin X", "0", 1, 0, FieldKind::Text},
            {&FileDialogFields::spriteOriginY, "Origin Y", "0", 1, 1, FieldKind::Text},
            {&FileDialogFields::spriteRegion, "Atlas region (X Y width height)", "Entire image", 2, -1, FieldKind::Text},
            {&FileDialogFields::spriteFrameCount, "Frame count", "Blank for static", 3, 0, FieldKind::Number},
            {&FileDialogFields::spriteFrameTime, "Seconds per frame", "0.15", 3, 1, FieldKind::Text},
        };

        struct DialogSpec {
            const FieldSpec* fields;
            std::size_t count;
            std::string_view title;
            std::string_view submit;
            std::string_view hint = "Ctrl+V paste   Tab next field   Esc cancel";
        };

        constexpr DialogSpec dialogSpec(FileDialogMode mode) {
            switch (mode) {
                case FileDialogMode::New: return {MAP_FIELDS, 6, "NEW MAP", "CREATE"};
                case FileDialogMode::Open:
                    return {MAP_FIELDS, 4, "OPEN MAP", "OPEN", "Native maps use saved tileset settings."};
                case FileDialogMode::SaveAs: return {MAP_FIELDS, 1, "SAVE MAP AS", "SAVE AS"};
                case FileDialogMode::RenameMarker:
                    return {MARKER_FIELDS, 1, "RENAME MARKER", "RENAME", "Ctrl+V paste   Esc cancel"};
                case FileDialogMode::OpenScene:
                    return {SCENE_PATH_FIELDS, 1, "OPEN SCENE", "OPEN", "Ctrl+V paste   Esc cancel"};
                case FileDialogMode::SaveSceneAs:
                    return {SCENE_PATH_FIELDS, 1, "SAVE SCENE AS", "SAVE AS", "Ctrl+V paste   Esc cancel"};
                case FileDialogMode::SaveSceneBranch:
                    return {SCENE_PATH_FIELDS, 1, "SAVE BRANCH AS SCENE", "SAVE", "Choose a new file   Ctrl+V paste   Esc cancel"};
                case FileDialogMode::SceneTransform: return {SCENE_TRANSFORM_FIELDS, 5, "NODE TRANSFORM", "APPLY"};
                case FileDialogMode::SceneSprite:
                    return {SCENE_SPRITE_FIELDS, 6, "SPRITE PROPERTIES", "APPLY",
                            "First frame's region for animation   Tab next field   Esc cancel"};
                case FileDialogMode::SceneTilemap:
                    return {MAP_FIELDS, 1, "TILEMAP REFERENCE", "APPLY", "Use a .tweny2map file   Ctrl+V paste   Esc cancel"};
                case FileDialogMode::SceneLink:
                    return {SCENE_PATH_FIELDS, 1, "LINKED SCENE", "APPLY", "Use a .tweny2scene file   Ctrl+V paste   Esc cancel"};
            }
            return {MAP_FIELDS, 1, "", ""};
        }

        const FieldSpec& fieldSpec(FileDialogMode mode, std::size_t index) {
            return dialogSpec(mode).fields[index];
        }

        struct DialogLayout {
            SDL_Rect panel{};
            SDL_Rect submit{};
            SDL_Rect cancel{};
            std::array<SDL_Rect, 6> inputs{};
        };

        DialogLayout makeLayout(FileDialogMode mode, int windowWidth, int windowHeight) {
            DialogLayout result;
            const auto spec = dialogSpec(mode);
            const int rows = spec.fields[spec.count - 1].row + 1;
            const int panelWidth = std::clamp(windowWidth - 48, 0, 664);
            const int panelHeight = 164 + rows * FIELD_STEP;
            result.panel = {(windowWidth - panelWidth) / 2, (windowHeight - panelHeight) / 2,
                            panelWidth, panelHeight};

            const int innerX = result.panel.x + PANEL_PADDING;
            const int innerWidth = std::max(0, panelWidth - 2 * PANEL_PADDING);
            const int halfWidth = std::max(0, (innerWidth - 16) / 2);
            for (std::size_t index = 0; index < spec.count; ++index) {
                const FieldSpec& field = spec.fields[index];
                const int x = innerX + (field.half == 1 ? halfWidth + 16 : 0);
                const int width = field.half < 0 ? innerWidth : halfWidth;
                result.inputs[index] = {x, result.panel.y + FIELD_TOP + field.row * FIELD_STEP,
                                        width, FIELD_HEIGHT};
            }

            const int buttonY = result.panel.y + panelHeight - 52;
            const int submitX = result.panel.x + panelWidth - PANEL_PADDING - 132;
            result.submit = {submitX, buttonY, 132, 32};
            result.cancel = {submitX - 115, buttonY, 104, 32};
            return result;
        }

        bool isContinuation(char byte) {
            return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
        }

        std::size_t previousCharacter(std::string_view text, std::size_t position) {
            if (position == 0) {
                return 0;
            }
            do {
                --position;
            } while (position > 0 && isContinuation(text[position]));
            return position;
        }

        std::size_t nextCharacter(std::string_view text, std::size_t position) {
            if (position == text.size()) {
                return position;
            }
            do {
                ++position;
            } while (position < text.size() && isContinuation(text[position]));
            return position;
        }

        std::size_t textCapacity(const SDL_Rect& box) {
            return static_cast<std::size_t>(std::max(0, box.w - 2 * FIELD_PADDING - 1) / TEXT_ADVANCE);
        }

        std::size_t visibleStart(std::string_view text, std::size_t caret, std::size_t capacity) {
            std::size_t start = caret > capacity ? caret - capacity : 0;
            while (start < caret && isContinuation(text[start])) {
                ++start;
            }
            return start;
        }

        void drawField(SDL_Renderer* renderer, const SDL_Rect& box, const FieldSpec& spec,
                       std::string_view value, bool focused, std::size_t caret, std::size_t anchor) {
            Ui::drawText(renderer, spec.label, box.x, box.y - 20, TEXT_SCALE, focused ? ACCENT : TEXT, box.w);
            Ui::fill(renderer, box, FIELD);
            Ui::outline(renderer, box, focused ? ACCENT : BORDER);

            const int x = box.x + FIELD_PADDING;
            const int y = box.y + (box.h - 7 * TEXT_SCALE) / 2;
            const int innerWidth = box.w - 2 * FIELD_PADDING;
            const auto capacity = textCapacity(box);
            if (!focused) {
                Ui::drawText(renderer, value.empty() ? spec.placeholder : value, x, y, TEXT_SCALE,
                             value.empty() ? MUTED : TEXT, innerWidth);
                return;
            }

            const auto start = visibleStart(value, caret, capacity);
            const auto end = std::min(value.size(), start + capacity);
            const auto selectedFrom = std::clamp(std::min(caret, anchor), start, end);
            const auto selectedTo = std::clamp(std::max(caret, anchor), start, end);
            if (selectedFrom != selectedTo) {
                Ui::fill(renderer, {x + static_cast<int>(selectedFrom - start) * TEXT_ADVANCE, box.y + 5,
                                    static_cast<int>(selectedTo - selectedFrom) * TEXT_ADVANCE, box.h - 10}, SELECTION);
            }

            Ui::drawText(renderer, value.empty() ? spec.placeholder : value.substr(start, end - start),
                         x, y, TEXT_SCALE, value.empty() ? MUTED : TEXT, innerWidth);
            if (caret == anchor) {
                const int caretX = x + static_cast<int>(caret - start) * TEXT_ADVANCE - 1;
                Ui::fill(renderer, {caretX, box.y + 6, 2, box.h - 12}, ACCENT);
            }
        }

        void drawError(SDL_Renderer* renderer, std::string_view error, int x, int y, int width) {
            const auto capacity = static_cast<std::size_t>(std::max(1, width / TEXT_ADVANCE));
            if (error.size() <= capacity) {
                Ui::drawText(renderer, error, x, y, TEXT_SCALE, ERROR, width);
                return;
            }
            const auto split = error.substr(0, capacity).find_last_of(' ');
            const auto firstLength = split != std::string_view::npos && split > capacity / 2 ? split : capacity;
            Ui::drawText(renderer, error.substr(0, firstLength), x, y, TEXT_SCALE, ERROR, width);
            error.remove_prefix(firstLength);
            if (error.front() == ' ') {
                error.remove_prefix(1);
            }
            Ui::drawText(renderer, error, x, y + 18, TEXT_SCALE, ERROR, width);
        }
    }

    void EditorDialog::open(FileDialogMode mode, const FileDialogFields& defaults) {
        m_fields = defaults;
        m_mode = mode;
        m_active = true;
        m_error.clear();
        focus(0);
        SDL_StartTextInput();
    }

    void EditorDialog::close() {
        if (m_active) {
            SDL_StopTextInput();
        }
        m_active = false;
    }

    void EditorDialog::setError(std::string error) {
        m_error = std::move(error);
    }

    void EditorDialog::focus(std::size_t field) {
        m_focusedField = field;
        m_caret = (m_fields.*fieldSpec(m_mode, m_focusedField).value).size();
        m_anchor = 0;
    }

    void EditorDialog::moveCaret(std::size_t position, bool extend) {
        m_caret = position;
        if (!extend) {
            m_anchor = m_caret;
        }
    }

    void EditorDialog::insert(std::string_view text) {
        text = text.substr(0, text.find_first_of("\r\n"));
        if (text.empty()) {
            return;
        }

        const auto& spec = fieldSpec(m_mode, m_focusedField);
        if (spec.kind == FieldKind::Number &&
            !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            m_error = "Use digits for " + std::string(spec.label) + ".";
            return;
        }

        auto& value = m_fields.*spec.value;
        const auto begin = std::min(m_caret, m_anchor);
        value.replace(begin, std::max(m_caret, m_anchor) - begin, text);
        moveCaret(begin + text.size(), false);
        m_error.clear();
    }

    void EditorDialog::erase(bool backward) {
        auto& value = m_fields.*fieldSpec(m_mode, m_focusedField).value;
        auto begin = std::min(m_caret, m_anchor);
        auto end = std::max(m_caret, m_anchor);
        if (begin == end) {
            if (backward) {
                begin = previousCharacter(value, begin);
            } else {
                end = nextCharacter(value, end);
            }
        }
        if (begin != end) {
            value.erase(begin, end - begin);
            moveCaret(begin, false);
            m_error.clear();
        }
    }

    EditorDialog::Result EditorDialog::handleKey(const SDL_KeyboardEvent& key) {
        const bool shift = (key.keysym.mod & KMOD_SHIFT) != 0;
        const bool shortcut = (key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0;
        const auto& value = m_fields.*fieldSpec(m_mode, m_focusedField).value;

        if (shortcut) {
            switch (key.keysym.sym) {
                case SDLK_a:
                    focus(m_focusedField);
                    return Result::None;
                case SDLK_v: {
                    const std::unique_ptr<char, decltype(&SDL_free)> clipboard(SDL_GetClipboardText(), SDL_free);
                    if (clipboard) {
                        insert(clipboard.get());
                    }
                    return Result::None;
                }
                case SDLK_c:
                case SDLK_x: {
                    const auto begin = std::min(m_caret, m_anchor);
                    const auto length = std::max(m_caret, m_anchor) - begin;
                    if (length != 0 && SDL_SetClipboardText(value.substr(begin, length).c_str()) == 0 && key.keysym.sym == SDLK_x) {
                        erase(false);
                    }
                    return Result::None;
                }
            }
        }

        switch (key.keysym.sym) {
            case SDLK_ESCAPE: return key.repeat == 0 ? Result::Cancel : Result::None;
            case SDLK_RETURN:
            case SDLK_KP_ENTER: return key.repeat == 0 ? Result::Submit : Result::None;
            case SDLK_TAB: {
                const auto count = dialogSpec(m_mode).count;
                focus((m_focusedField + (shift ? count - 1 : 1)) % count);
                break;
            }
            case SDLK_HOME: moveCaret(0, shift); break;
            case SDLK_END: moveCaret(value.size(), shift); break;
            case SDLK_LEFT:
                moveCaret(!shift && m_caret != m_anchor ? std::min(m_caret, m_anchor) : previousCharacter(value, m_caret), shift);
                break;
            case SDLK_RIGHT:
                moveCaret(!shift && m_caret != m_anchor ? std::max(m_caret, m_anchor) : nextCharacter(value, m_caret), shift);
                break;
            case SDLK_BACKSPACE: erase(true); break;
            case SDLK_DELETE: erase(false); break;
        }
        return Result::None;
    }

    EditorDialog::Result EditorDialog::handleEvent(const SDL_Event& event, int windowWidth, int windowHeight) {
        if (!m_active) {
            return Result::None;
        }

        if (event.type == SDL_TEXTINPUT) {
            insert(event.text.text);
        } else if (event.type == SDL_KEYDOWN) {
            return handleKey(event.key);
        } else if (event.type == SDL_DROPFILE && event.drop.file) {
            const std::size_t destination = fieldSpec(m_mode, m_focusedField).kind == FieldKind::Path ? m_focusedField : 0;
            const auto& spec = fieldSpec(m_mode, destination);
            if (spec.kind == FieldKind::Path) {
                m_fields.*spec.value = event.drop.file;
                focus(destination);
                moveCaret(m_caret, false);
                m_error.clear();
            }
        } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            const auto layout = makeLayout(m_mode, windowWidth, windowHeight);
            const SDL_Point point{event.button.x, event.button.y};
            if (SDL_PointInRect(&point, &layout.submit)) {
                return Result::Submit;
            }
            if (SDL_PointInRect(&point, &layout.cancel)) {
                return Result::Cancel;
            }

            for (std::size_t index = 0; index < dialogSpec(m_mode).count; ++index) {
                const auto& box = layout.inputs[index];
                if (!SDL_PointInRect(&point, &box)) {
                    continue;
                }

                const auto capacity = textCapacity(box);
                const auto& value = m_fields.*fieldSpec(m_mode, index).value;
                const bool alreadyFocused = index == m_focusedField;
                const auto start = alreadyFocused ? visibleStart(value, m_caret, capacity) : 0;
                const int relativeX = std::max(0, point.x - box.x - FIELD_PADDING);
                auto position = std::min(value.size(), start + static_cast<std::size_t>((relativeX + TEXT_ADVANCE / 2) / TEXT_ADVANCE));
                while (position > start && position < value.size() && isContinuation(value[position])) {
                    --position;
                }
                m_focusedField = index;
                moveCaret(position, alreadyFocused && (SDL_GetModState() & KMOD_SHIFT) != 0);
                break;
            }
        }
        return Result::None;
    }

    void EditorDialog::draw(SDL_Renderer* renderer, int windowWidth, int windowHeight) const {
        if (!m_active) {
            return;
        }

        const auto layout = makeLayout(m_mode, windowWidth, windowHeight);
        const auto dialog = dialogSpec(m_mode);
        Ui::fill(renderer, {0, 0, windowWidth, windowHeight}, {5, 10, 17, 187});
        Ui::fill(renderer, {layout.panel.x + 5, layout.panel.y + 6, layout.panel.w, layout.panel.h}, {2, 7, 12, 178});
        Ui::fill(renderer, layout.panel, PANEL);
        Ui::outline(renderer, layout.panel, BORDER);
        Ui::fill(renderer, {layout.panel.x, layout.panel.y, layout.panel.w, 3}, ACCENT);

        const int contentX = layout.panel.x + PANEL_PADDING;
        const int contentWidth = layout.panel.w - 2 * PANEL_PADDING;
        Ui::drawText(renderer, dialog.title, contentX, layout.panel.y + 21, 3, TEXT, contentWidth);
        Ui::fill(renderer, {contentX, layout.panel.y + 52, contentWidth, 1}, BORDER);

        for (std::size_t index = 0; index < dialog.count; ++index) {
            const auto& spec = dialog.fields[index];
            drawField(renderer, layout.inputs[index], spec, m_fields.*spec.value,
                      index == m_focusedField, m_caret, m_anchor);
        }
        SDL_SetTextInputRect(&layout.inputs[m_focusedField]);

        const int messageY = layout.submit.y - 45;
        if (m_error.empty()) {
            Ui::drawText(renderer, dialog.hint, contentX, messageY,
                         TEXT_SCALE, MUTED, contentWidth);
        } else {
            drawError(renderer, m_error, contentX, messageY, contentWidth);
        }
        Ui::drawButton(renderer, layout.cancel, "CANCEL", true, false);
        Ui::drawButton(renderer, layout.submit, dialog.submit, true, true);
    }
}
