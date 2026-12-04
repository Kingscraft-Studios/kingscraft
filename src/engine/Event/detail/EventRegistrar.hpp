#pragma once
#include "engine/Event/detail/TypeTag.hpp"
#include "engine/Bus/Message.hpp"
#include "engine/Event/EventPriority.hpp"
#include "engine/Event/Events/Event.hpp"
#include "engine/Event/Listener.hpp"

namespace kc::engine::detail {

    struct EventRegistrar {
        template<typename L, typename E>
        static constexpr bool handles() {
            return requires {
                L::template kcOnEvent<L>(*(Listener*)nullptr, *(Event*)nullptr,
                                         (TypeTag<E>*)nullptr);
            };
        }

        template<typename L, typename E>
        static constexpr EventPriority priority() {
            return L::kcPriority((TypeTag<E>*)nullptr);
        }

        template<typename L, typename E>
        static constexpr ThreadName thread() {
            return L::kcThread((TypeTag<E>*)nullptr);
        }
    };

}
