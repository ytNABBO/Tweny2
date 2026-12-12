#pragma once

#include "../editor/Playtest.h"
#include "core/Node2D.h"

#include <string>

namespace Tweny2 {
    class Tilemap2D;
}

namespace Tweny2SceneEditor {
    class ScenePlaytest {
    public:
        // The map node and its ancestors stay in place for the duration of the playtest.
        bool start(const Tweny2::Tilemap2D& node, std::string& error);
        void step(float screenMoveX, float screenMoveY, float deltaTime);
        SDL_FPoint viewOffset(SDL_Rect viewport) const;

        // Draw after the scene in the same SDL viewport.
        void draw(SDL_Renderer* renderer, SDL_Rect viewport) const;

    private:
        const Tweny2::Tilemap* m_map = nullptr;
        Tweny2::Transform2D m_transform;
        Tweny2Editor::PlaytestPlayer m_player;
    };
}
