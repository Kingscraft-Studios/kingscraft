#pragma once

namespace kc::engine::detail {

    template<typename EventType>
    struct TypeTag {
        using type = EventType;
    };
}