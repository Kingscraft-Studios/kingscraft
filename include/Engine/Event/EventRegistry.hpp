#pragma once
#include <mutex>
#include <unordered_set>

#include "Events/BlockBreakEvent.hpp"
#include "Events/BlockChangedEvent.hpp"
#include "Events/BlockPlaceEvent.hpp"
#include "Events/ChunkLoadedEvent.hpp"
#include "Events/ChunkUnloadedEvent.hpp"
#include "Events/MetricsUpdateEvent.hpp"
#include "Events/PlayerDeathEvent.hpp"
#include "Events/PlayerRespawnEvent.hpp"
#include "Events/RegistryReloadEvent.hpp"
#include "detail/TypeId.hpp"
#include "detail/TypeTag.hpp"

namespace kc::engine {

    namespace detail {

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

    // TODO
    // COMPILE-TIME list of every event type the engine can dispatch.
    // When a new event class is created, add it here (one line). This is the
    // list registerListener<L>() folds over to discover L's handlers.
    using EventRegistryTypes = detail::TypeList<
        RegistryReloadEvent,
        BlockBreakEvent,
        BlockPlaceEvent,
        BlockChangedEvent,
        PlayerDeathEvent,
        PlayerRespawnEvent,
        ChunkLoadedEvent,
        ChunkUnloadedEvent,
        MetricsUpdateEvent
    >;

    // Runtime, auto-populated "which types have been seen/fired" directory.
    class EventRegistry {
    public:
        static EventRegistry& get();

        template<typename EventType>
        void ensure() {
            ensureId(detail::typeId<EventType>());
        }

        bool contains(uint64_t typeId) const {
            std::lock_guard<std::mutex> lock(mutex);
            return known.count(typeId) > 0;
        }

        size_t size() const {
            std::lock_guard<std::mutex> lock(mutex);
            return known.size();
        }

    private:
        EventRegistry() = default;
        void ensureId(uint64_t typeId);

        mutable std::mutex mutex;
        std::unordered_set<uint64_t> known;

    };


}
