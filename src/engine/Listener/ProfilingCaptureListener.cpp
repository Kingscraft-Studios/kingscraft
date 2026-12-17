#include "engine/Listener/ProfilingCaptureListener.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"
#include "engine/Threads/Kingscraft.hpp"

namespace kc::engine {

    void ProfilingCaptureListener::onMetricsUpdate(MetricsUpdateEvent& event) {
        ProfilingCapture& capture = Runtime::get().kingscraft->getProfilerCapture();
        if (capture.isActive())
            capture.feedFrame(event.getMetrics());
    }

}
