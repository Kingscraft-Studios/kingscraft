#pragma once

#include <memory>
#include <utility>

namespace kc::engine {

    template<typename T>
    using Ptr = std::unique_ptr<T>;

    template<typename T, typename... Args>
    [[nodiscard]] Ptr<T> MakePtr(Args&&... args) {
        return std::make_unique<T>(std::forward<Args>(args)...);
    }

}