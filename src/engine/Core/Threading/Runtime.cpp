#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"

namespace kc::engine {
    Runtime& Runtime::get() {
        static Runtime instance;
        return instance;
    }
}
