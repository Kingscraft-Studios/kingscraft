#include "engine/Core/Observability/Observability.hpp"

#include "../../Event/Core/EventManager.hpp"
#include "engine/Event/Events/MetricsUpdateEvent.hpp"

namespace kc::engine {

    void Observability::start() {
        metrics_.clear();
    }

    void Observability::update(const GameLogicMetrics& cpu, const RenderThreadMetrics& gpu) {
        // Copy both halves into one snapshot before publishing, so the event
        // carries a consistent frame and never aliases the live metrics.
        metrics_.cpu() = cpu;
        metrics_.gpu() = gpu;

        EventManager::get().callEventAsync<MetricsUpdateEvent>(metrics_.snapshot());
    }

    void Observability::cleanup() {
        metrics_.clear();
    }

}
