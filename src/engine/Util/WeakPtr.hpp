#pragma once

#include <memory>

#include "SharedPtr.hpp"

namespace kc::engine {

    template<typename T>
    using WeakPtr = std::weak_ptr<T>;

    template<typename T>
    [[nodiscard]] WeakPtr<T> MakeWeakPtr(const SharedPtr<T>& ptr) {
        return ptr;
    }

}
