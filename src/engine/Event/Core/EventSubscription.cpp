#include "engine/Event/Core//EventSubscription.hpp"
#include "EventManager.hpp"

namespace kc::engine {
    EventSubscription::~EventSubscription() {
        unsubscribe();
    }

    void EventSubscription::unsubscribe() {
        if (manager) {
            manager->unregisterSubscription(subscriptionId);
            manager = nullptr;
            subscriptionId = 0;
        }
    }
}
