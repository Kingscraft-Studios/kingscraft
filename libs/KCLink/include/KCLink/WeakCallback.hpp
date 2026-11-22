#pragma once

#include <memory>
#include <utility>

namespace kc::link {

    // Binds a handler to an object's lifetime. If the object is gone when the
    // handler fires, the call is dropped instead of dereferencing a stale
    // pointer. The member function must accept all arguments the handler type
    // supplies.
    template <class Owner, class Method>
    auto weakCallback(std::weak_ptr<Owner> owner, Method method) {
        return [owner = std::move(owner), method = std::move(method)](auto&&... args) {
            if (auto locked = owner.lock())
                (locked.get()->*method)(std::forward<decltype(args)>(args)...);
        };
    }

    template <class Owner, class Method>
    auto weakCallback(const std::shared_ptr<Owner>& owner, Method method) {
        return weakCallback(std::weak_ptr<Owner>(owner), method);
    }

    // Lifetime-token form for singletons or objects that cannot be held by
    // shared_ptr. The callback only runs while the token is alive.
    template <class Callback>
    auto weakInvoke(std::weak_ptr<void> lifetime, Callback callback) {
        return [lifetime = std::move(lifetime), callback = std::move(callback)]
               (auto&&... args) {
            if (lifetime.lock()) callback(std::forward<decltype(args)>(args)...);
        };
    }

}
