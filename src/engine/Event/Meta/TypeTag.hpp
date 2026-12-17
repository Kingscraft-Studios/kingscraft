#pragma once

namespace kc::engine {

    template<typename EventType>
    struct TypeTag {
        using type = EventType;
    };
}