#include "Event/EventSubscription.hpp"
#include "Event/EventManager.hpp"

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
