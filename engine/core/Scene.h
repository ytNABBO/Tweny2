#pragma once

namespace Tweny2 {
    class Scene {
        public:
            virtual ~Scene() = default;

            virtual void update(float deltaTime) = 0;
            virtual void render() = 0;
    };
}
