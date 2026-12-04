#pragma once

#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"

namespace kc::engine {

    class Metrics {
    public:
        void clear();

        GameLogicMetrics& cpu();
        RenderThreadMetrics& gpu();

        FrameMetrics snapshot() const;

    private:
        FrameMetrics current_;
    };

}
