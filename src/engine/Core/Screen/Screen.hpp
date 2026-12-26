#pragma once

#include <vector>

#include "engine/Renderer/Frame/FrameScene.hpp"

namespace kc::engine {

    class Kingscraft;

    class Screen {
    public:
        explicit Screen(Kingscraft& kingscraft) : kingscraft_(kingscraft) {}
        virtual ~Screen() = default;

        virtual void init() = 0;
        virtual void tick(double dt) = 0;
        virtual void render(FrameScene& scene) = 0;
        virtual void cleanup() = 0;

        virtual void onMouseButton(int button, int action, int mods) {}
        virtual void onScroll(double dx, double dy) {}

    protected:
        Kingscraft& kingscraft_;
    };

} // namespace kc::engine
