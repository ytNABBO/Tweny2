#pragma once

#include <optional>
#include "Animation.h"
#include "core/Node2D.h"

namespace Tweny2 {
    struct SpriteAnimationData {
        int frameCount = 1;
        float secondsPerFrame = 0.15f;
    };

    class Sprite2D : public Node2D {
    public:
        // The texture must outlive the sprite while assigned.
        explicit Sprite2D(Texture* texture = nullptr) : m_texture(texture) {}
        // Assigning a different texture clears the animation.
        void setTexture(Texture* texture);

        // A region selects part of the texture. An empty optional uses the whole texture.
        // Setting the region clears its previous animation.
        void setRegion(std::optional<SDL_Rect> region);

        // The origin is the pivot in pixels from the top left of the selected image.
        void setOrigin(SDL_FPoint origin) { m_origin = origin; }

        // Play consecutive horizontal frames starting at the region. A failed setup preserves the sprite.
        bool setAnimation(SpriteAnimationData data);
        void clearAnimation() { m_animation = {}; }
        void setAnimationPaused(bool paused) { m_animation.setPaused(paused); }
        void restartAnimation() { m_animation.reset(); }

    protected:
        void onUpdate(float deltaTime) override { m_animation.update(deltaTime); }
        void onDraw(SDL_Renderer* renderer, const Transform2D& screenTransform) const override;
        std::optional<SDL_FRect> localBounds() const override;

    private:
        std::optional<SDL_Rect> frameSource() const;

        Texture* m_texture;
        std::optional<SDL_Rect> m_region;
        SDL_FPoint m_origin{0.0f, 0.0f};
        Animation m_animation;
    };
}
