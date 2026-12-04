#pragma once

namespace kc::engine {

    class Gravity {
    public:
        static float apply(float velocityY, float dt);
    };

} // namespace kc::engine
