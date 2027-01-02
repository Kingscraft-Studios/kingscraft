#pragma once

#include <memory>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

    class Bootstrapper {
    public:
        static void Init();
        static void Shutdown();
        static Bootstrapper& Get();

        void load();

    private:
        static Ptr<Bootstrapper> instance_;
    };

} // namespace kc::engine