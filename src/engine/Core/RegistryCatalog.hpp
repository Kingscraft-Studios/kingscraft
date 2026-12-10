#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "engine/Bus/RequestGroup.hpp"
#include "engine/Core/Registry.hpp"

namespace kc::engine {

// Collects work that must finish after every registry builder has registered
// its identity objects. Builders register objects synchronously and defer only
// the payload fill (model/texture load) here. Deferred tasks run in builder
// order, so an earlier registry's payloads settle before a later registry is
// considered ready.
class RegistryBuild {
public:
    // Owns every request issued by a builder. It outlives the finalizer pass
    // (the RegistryBuild is a local in buildAll), so deferred payload fills can
    // hold a stable handle reference. Destructing it cancels anything left.
    RequestGroup requests;

    void defer(std::function<void()> finalize) {
        finalizers_.push_back(std::move(finalize));
    }

    void runFinalizers();

private:
    std::vector<std::function<void()>> finalizers_;
};

using RegistryBuildFn = void (*)(RegistryBuild&);

class RegistryCatalog {
public:
    struct Entry {
        std::string name;
        IRegistryBase* registry;
        RegistryBuildFn build;
        int order;
    };

    // Registers a registry type and the function that populates it. Place one
    // instance at namespace scope in the registration class's .cpp so adding a
    // new registry type does not require editing any central file.
    template<typename T>
    struct Registration {
        Registration(std::string name, RegistryBuildFn build, int order = 0) {
            RegistryCatalog::add<T>(std::move(name), build, order);
        }
    };

    template<typename T>
    static void add(std::string name, RegistryBuildFn build, int order = 0) {
        insert(Entry{std::move(name), &Registry<T>::getRegistry(), build, order});
    }

    // Calls every registered builder in ascending order (stable for equal
    // orders), then runs all deferred finalizers. Objects exist after the
    // builder pass; payloads are complete once this returns.
    static void buildAll();

    // Clears every registered registry through the type-erased base.
    static void clearAll();

    static const std::vector<Entry>& entries();

private:
    static void insert(Entry entry);
};

} // namespace kc::engine
