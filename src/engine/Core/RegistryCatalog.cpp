#include "engine/Core/RegistryCatalog.hpp"

#include <algorithm>
#include <exception>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {

namespace {
    std::vector<RegistryCatalog::Entry>& storage() {
        static std::vector<RegistryCatalog::Entry> entries;
        return entries;
    }
}

void RegistryCatalog::insert(Entry entry) {
    auto& entries = storage();
    for (const auto& existing : entries) {
        if (existing.registry == entry.registry) return;
    }
    entries.push_back(std::move(entry));
}

void RegistryBuild::runFinalizers() {
    for (auto& finalize : finalizers_) {
        if (!finalize) continue;

        try {
            finalize();
        } catch (const std::exception& e) {
            LogUtils::error(ThreadName::Worker, "Registry",
                StringUtils::build("Registry payload finalizer failed: {}", e.what()));
        } catch (...) {
            LogUtils::error(ThreadName::Worker, "Registry",
                "Registry payload finalizer failed with an unknown exception");
        }
    }

    finalizers_.clear();
}

void RegistryCatalog::buildAll() {
    auto& entries = storage();

    std::unordered_map<int, std::vector<std::string>> namesByOrder;
    for (const auto& entry : entries) {
        namesByOrder[entry.order].push_back(entry.name);
    }

    for (const auto& [order, names] : namesByOrder) {
        if (names.size() < 2) continue;

        std::string joined;
        for (const auto& name : names) {
            if (!joined.empty()) joined += ", ";
            joined += StringUtils::build("'{}'", name);
        }

        LogUtils::warn(ThreadName::Worker,
            "Registry", StringUtils::build(
                "build order {} is shared by {}; relative build order is unspecified.",
                order, joined));
    }

    std::stable_sort(entries.begin(), entries.end(),
        [](const Entry& a, const Entry& b) { return a.order < b.order; });

    // Identity pass: every builder adds its objects synchronously, so later
    // builders can hold keys/references to earlier objects.
    RegistryBuild build;
    for (const auto& entry : entries) {
        if (entry.build) entry.build(build);
    }

    // Payload pass: wait for the async loads and fill the objects in place.
    build.runFinalizers();
}

void RegistryCatalog::clearAll() {
    for (const auto& entry : storage()) {
        if (entry.registry) entry.registry->clear();
    }
}

const std::vector<RegistryCatalog::Entry>& RegistryCatalog::entries() {
    return storage();
}

} // namespace kc::engine
