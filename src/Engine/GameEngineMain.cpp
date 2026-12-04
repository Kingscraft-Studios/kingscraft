#include "GameEngineMain.hpp"
#include <KCLink/KCLink.hpp>

#include "Bus/MessageBus.hpp"
#include "Core/WorkerPool.hpp"
#include "IPC/Messages/LogMessage.hpp"
#include "Threads/Engine.hpp"
#include "Threads/IO.hpp"
#include "Util/LogUtils.hpp"

#include <exception>
#include <stdexcept>
#include <string>

namespace kc::engine {
    int GameEngineMain::initialize(const std::string& ipcPath,
                                   std::optional<std::int64_t> uptimeOriginNs) {
        link::Connection connection;
        try {
            link::Client client;
            connection = client.connect(ipcPath);
        } catch (const std::exception& error) {
            throw std::runtime_error(
                std::string("[Game Engine] KCLink connect failed: ") + error.what());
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
        Engine::Get().Shutdown();

        WorkerPool::get().stop();

        IO::Shutdown();

        LogUtils::info(ThreadName::Engine, "Core", "Kingscraft Engine stopped");
        MessageBus::Shutdown();

        LogUtils::clearSink();
        connection.disconnect();
        return 0;
    }
}
