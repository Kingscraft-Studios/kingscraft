#pragma once
#include <functional>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "engine/Bus/Message.hpp"
#include "common/Logging/LogLevel.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Util/TimeUtil.hpp"

namespace kc::engine {

    class LogUtils {
    public:
        using LogSink = std::function<void(common::LogLevel, const std::string&)>;

        // When a sink is installed, formatted lines are forwarded to it instead
        // of being printed locally. If forwarding throws, the sink is removed
        // and the line falls back to the terminal so logging never goes silent.
        static void setSink(LogSink sink) {
            std::lock_guard lock(mutex_);
            sink_ = std::move(sink);
        }

        static void clearSink() {
            std::lock_guard lock(mutex_);
            sink_ = nullptr;
        }

        static void info(ThreadName sender, std::string_view category, std::string data) {
            log(sender, category, data, common::INFO);
        }

        static void warn(ThreadName sender, std::string_view category, std::string data) {
            log(sender, category, data, common::WARN);
        }

        static void error(ThreadName sender, std::string_view category, std::string data) {
            log(sender, category, data, common::ERROR);
        }

        static void debug(ThreadName sender, std::string_view category, std::string data) {
            log(sender, category, data, common::DEBUG);
        }

    private:
        static void log(ThreadName sender, std::string_view category, std::string data, common::LogLevel level) {
            std::lock_guard lock(mutex_);

            std::ostringstream uptime;
            uptime << std::fixed << std::setprecision(3) << TimeUtil::uptimeSeconds();

            const std::string line = StringUtils::build("[", uptime.str(), "/", common::logLevelName(level), "] [",
                                                        threadToString(sender), "/", category, "] ", data);

            if (sink_) {
                try {
                    sink_(level, line);
                    return;
                } catch (...) {
                    sink_ = nullptr;
                }
            }

            if (level == common::ERROR || level == common::WARN) {
                std::cerr << line << std::endl;
            } else {
                std::cout << line << std::endl;
            }
        }

        static const char* threadToString(ThreadName thread) {
            switch (thread) {
            case ThreadName::Unknown:     return "Unknown";
            case ThreadName::Engine:      return "Engine";
            case ThreadName::Renderer:    return "Renderer";
            case ThreadName::Registry:    return "Registry";
            case ThreadName::Input:       return "Input";
            case ThreadName::GameLogic:   return "GameLogic";
            case ThreadName::WorkerPool:  return "WorkerPool";
            case ThreadName::Worker:      return "Worker";
            }

            return "Unknown";
        }

        inline static std::mutex mutex_;
        inline static LogSink sink_;
    };
}
