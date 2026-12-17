#pragma once
#include "TypeTag.hpp"

namespace kc::engine {

    template<typename... Ts>
        struct TypeList {};

    template<typename List>
    struct TypeListFor;

    template<typename... Ts>
    struct TypeListFor<TypeList<Ts...>> {
        template<typename Fn>
        static void forEach(Fn&& fn) {
            (fn(TypeTag<Ts>{}), ...);
        }
    };
}
