#include "engine/Listener/ProfilingCaptureListener.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Threads/RenderThread.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"

namespace kc::engine {

    void ProfilingCaptureListener::onMetricsUpdate(MetricsUpdateEvent& event) {
        if (!Runtime::get().renderThread) return;
        ProfilingCapture& capture = Runtime::get().renderThread->getProfilerCapture();
        if (capture.isActive())
            capture.feedFrame(event.getMetrics());
    }

}
