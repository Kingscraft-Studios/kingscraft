#include "engine/Bus/RequestGroup.hpp"

namespace kc::engine {

RequestGroup::~RequestGroup() {
    cancelAll();
}

void RequestGroup::cancelAll() {
    for (auto& entry : entries_) {
        if (entry.cancel) entry.cancel();
    }
}

bool RequestGroup::waitAll() {
    bool ok = true;
    for (auto& entry : entries_) {
        if (entry.wait) ok = entry.wait() && ok;
    }
    return ok;
}

bool RequestGroup::allReady() const {
    for (const auto& entry : entries_) {
        if (entry.ready && !entry.ready()) return false;
    }
    return true;
}

std::size_t RequestGroup::size() const {
    return entries_.size();
}

bool RequestGroup::empty() const {
    return entries_.empty();
}

} // namespace kc::engine
