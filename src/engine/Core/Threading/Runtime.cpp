#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Threads/RenderThread.hpp"
#include "engine/Threads/Kingscraft.hpp"
#include "engine/Threads/InputThread.hpp"

namespace kc::engine {
    Runtime& Runtime::get() {
        static Runtime instance;
        return instance;
    }
}
