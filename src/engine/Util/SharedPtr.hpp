#pragma once

#include <memory>
#include <utility>

namespace kc::engine {

    template<typename T>
    using SharedPtr = std::shared_ptr<T>;

    template<typename T, typename... Args>
    [[nodiscard]] SharedPtr<T> MakeSharedPtr(Args&&... args) {
        return std::make_shared<T>(std::forward<Args>(args)...);
    }

}