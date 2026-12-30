#include "engine/Core/Blocks/Block.hpp"

#include <chrono>
#include <exception>
#include <string>

#include "engine/Bus/MessageBus.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {

    Block::Block(std::string name, std::string modelName)
        : name_(std::move(name)) {
        std::string path = "resources/models/block/";
        path += modelName;
        path += ".json";

        // Start the load before doing anything else so the Engine thread can
        // work while the remaining identity fields are assigned.
        auto handle = MessageBus::Get().request<BlockModel>(ThreadName::Engine,
            [path]() {
                return IO::Get().getBuiltinTemplates().getModelTemplate().load(path);
            });

        // Bounded so a dead/blocked target cannot hang the registry build.
        // A failed load leaves the default (empty) model in place instead of
        // aborting the whole build.
        try {
            model_ = handle.get_for(std::chrono::seconds(5));
        } catch (const std::exception& e) {
            LogUtils::error(ThreadName::Worker, "Block",
                StringUtils::build("Failed to load model '{}': {}", path, e.what()));
        }
    }

} // namespace kc::engine
