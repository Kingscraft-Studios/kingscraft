#include "engine/EngineLauncher.hpp"
#include <KCLink/KCLink.hpp>

#include "engine/Bus/MessageBus.hpp"
#include "engine/Event/Meta/CurrentThread.hpp"
#include "engine/Core/Threading/WorkerPool.hpp"
#include "common/IPC/Messages/LogMessage.hpp"
#include "engine/Core/Threading/Threads/Engine.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

#include <exception>
#include <stdexcept>
#include <string>

namespace kc::engine {
    int EngineLauncher::run(const std::string& ipcPath,
                                   std::optional<std::int64_t> uptimeOriginNs) {
        auto engineThread = setCurrentThread(ThreadName::Engine);
        link::Connection connection;
        try {
            link::Client client;
            connection = client.connect(ipcPath);
        } catch (const std::exception& error) {
            throw std::runtime_error(
                StringUtils::build("[Game Engine] KCLink connect failed: {}", error.what()));
        }

        if (uptimeOriginNs) {
            TimeUtil::InitFromNanos(*uptimeOriginNs);
        } else {
            TimeUtil::Init();
        }

        LogUtils::setSink([&connection](common::LogLevel level, const std::string& formattedMessage) {
            connection.sendMessage(common::ipc::LogMessage(level, formattedMessage).toLinkMessage());
        });

        MessageBus::Init();

        IO::Init();

        LogUtils::info(ThreadName::Engine, "Core", "Kingscraft Engine starting");

        WorkerPool::get().start();

        Engine::Get().Init(connection);
        Engine::Get().run();
        Engine::Get().signalQuit();
        Engine::Get().Shutdown();

        IO::Shutdown();

        LogUtils::info(ThreadName::Engine, "Core", "Kingscraft Engine stopped");
        MessageBus::Shutdown();

        LogUtils::clearSink();
        connection.disconnect();
        return 0;
    }
}
