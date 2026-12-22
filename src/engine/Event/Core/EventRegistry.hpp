#pragma once
#include <mutex>
#include <unordered_set>

#include "engine/Event/Meta/TypeId.hpp"
#include "engine/Event/Meta/TypeList.hpp"
#include "engine/Event/Events/BlockBreakEvent.hpp"
#include "engine/Event/Events/BlockChangedEvent.hpp"
#include "engine/Event/Events/BlockPlaceEvent.hpp"
#include "engine/Event/Events/ChunkLoadedEvent.hpp"
#include "engine/Event/Events/ChunkUnloadedEvent.hpp"
#include "engine/Event/Events/CursorTypeChangeEvent.hpp"
#include "engine/Event/Events/MetricsUpdateEvent.hpp"
#include "engine/Event/Events/PlayerDeathEvent.hpp"
#include "engine/Event/Events/PlayerRespawnEvent.hpp"
#include "engine/Event/Events/RegistryBuildEvent.hpp"

namespace kc::engine {

    // TODO
    // COMPILE-TIME list of every event type the engine can dispatch.
    // When a new event class is created, add it here (one line). This is the
    // list registerListener<L>() folds over to discover L's handlers.
    using EventRegistryTypes = TypeList<
        RegistryBuildEvent,
        BlockBreakEvent,
        BlockPlaceEvent,
        BlockChangedEvent,
        PlayerDeathEvent,
        PlayerRespawnEvent,
        ChunkLoadedEvent,
        ChunkUnloadedEvent,
        MetricsUpdateEvent,
        CursorTypeChangeEvent
    >;

    // Runtime, autopopulated "which types have been seen/fired" directory.
    class EventRegistry {
    public:
        static EventRegistry& get();

        template<typename EventType>
        void ensure() {
            ensureId(typeId<EventType>());
        }

        bool contains(uint64_t typeId) const {
            std::lock_guard lock(mutex);
            return known.count(typeId) > 0;
        }

        size_t size() const {
            std::lock_guard lock(mutex);
            return known.size();
        }

    private:
        EventRegistry() = default;
        void ensureId(uint64_t typeId);

        mutable std::mutex mutex;
        std::unordered_set<uint64_t> known;

    };


}
