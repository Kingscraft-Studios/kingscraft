#include "common/Platform/Process.hpp"

#include <spawn.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

extern char** environ;

namespace kc::common::platform {
    namespace {
        int exitCodeFromStatus(int status) {
            if (WIFEXITED(status)) return WEXITSTATUS(status);
            if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
            return 1;
        }
    }

    ProcessId currentProcessId() noexcept {
        return static_cast<ProcessId>(::getpid());
    }

    ProcessId spawn(const std::string& executable,
                    const std::vector<std::string>& args) {
        std::vector<char*> arguments;
        arguments.reserve(args.size() + 1);
        for (const std::string& argument : args) {
            // posix_spawn does not modify argv strings.
            arguments.push_back(const_cast<char*>(argument.c_str()));
        }
        arguments.push_back(nullptr);

        pid_t child = -1;
        const int error = ::posix_spawn(
            &child, executable.c_str(), nullptr, nullptr,
            arguments.data(), environ);
        if (error != 0) {
            throw std::system_error(error, std::generic_category(), "posix_spawn");
        }
        return static_cast<ProcessId>(child);
    }

    int waitForExit(ProcessId process) {
        int status = 0;
        while (::waitpid(static_cast<pid_t>(process), &status, 0) < 0) {
            if (errno == EINTR) continue;
            throw std::system_error(errno, std::generic_category(), "waitpid");
        }
        return exitCodeFromStatus(status);
    }

    bool tryWaitForExit(ProcessId process, int& exitCode) {
        int status = 0;
        pid_t result;
        do {
            result = ::waitpid(static_cast<pid_t>(process), &status, WNOHANG);
        } while (result < 0 && errno == EINTR);

        if (result < 0) {
            throw std::system_error(errno, std::generic_category(), "waitpid");
        }
        if (result == 0) return false;

        exitCode = exitCodeFromStatus(status);
        return true;
    }

    int terminateAndWait(ProcessId process) {
        const pid_t pid = static_cast<pid_t>(process);

        if (::kill(pid, SIGTERM) < 0 && errno != ESRCH) {
            throw std::system_error(errno, std::generic_category(), "kill(SIGTERM)");
        }

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (std::chrono::steady_clock::now() < deadline) {
            int exitCode = 0;
            if (tryWaitForExit(process, exitCode)) return exitCode;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        if (::kill(pid, SIGKILL) < 0 && errno != ESRCH) {
            throw std::system_error(errno, std::generic_category(), "kill(SIGKILL)");
        }
        return waitForExit(process);
    }

} // namespace kc::common::platform
