#include "common/Platform/Process.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace kc::common::platform {
    namespace {
        HANDLE asHandle(ProcessId process) {
            return reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(process));
        }

        std::string commandLine(const std::vector<std::string>& args) {
            std::string result;
            for (const std::string& argument : args) {
                if (!result.empty()) result.push_back(' ');
                result.push_back('"');
                for (const char character : argument) {
                    if (character == '"') result.push_back('\\');
                    result.push_back(character);
                }
                result.push_back('"');
            }
            return result;
        }
    }

    ProcessId currentProcessId() noexcept {
        return static_cast<ProcessId>(::GetCurrentProcessId());
    }

    ProcessId spawn(const std::string& executable,
                    const std::vector<std::string>& args) {
        (void)executable; // argv[0] already contains it.

        std::string line = commandLine(args);
        line.push_back('\0');

        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION information{};

        if (::CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, 0,
                             nullptr, nullptr, &startup, &information) == FALSE) {
            throw std::system_error(static_cast<int>(::GetLastError()),
                                    std::system_category(), "CreateProcessA");
        }
        ::CloseHandle(information.hThread);

        return static_cast<ProcessId>(
            reinterpret_cast<std::intptr_t>(information.hProcess));
    }

    int waitForExit(ProcessId process) {
        HANDLE handle = asHandle(process);
        if (::WaitForSingleObject(handle, INFINITE) != WAIT_OBJECT_0) {
            throw std::system_error(static_cast<int>(::GetLastError()),
                                    std::system_category(), "WaitForSingleObject");
        }

        DWORD code = 0;
        if (::GetExitCodeProcess(handle, &code) == FALSE) {
            throw std::system_error(static_cast<int>(::GetLastError()),
                                    std::system_category(), "GetExitCodeProcess");
        }
        ::CloseHandle(handle);
        return static_cast<int>(code);
    }

    bool tryWaitForExit(ProcessId process, int& exitCode) {
        HANDLE handle = asHandle(process);
        DWORD code = 0;
        if (::GetExitCodeProcess(handle, &code) == FALSE) {
            throw std::system_error(static_cast<int>(::GetLastError()),
                                    std::system_category(), "GetExitCodeProcess");
        }
        if (code == STILL_ACTIVE) return false;

        exitCode = static_cast<int>(code);
        ::CloseHandle(handle);
        return true;
    }

    int terminateAndWait(ProcessId process) {
        // Windows has no portable SIGTERM equivalent for child processes; a
        // console Ctrl+C would also signal this process tree.
        if (::TerminateProcess(asHandle(process), 1) == FALSE) {
            const DWORD error = ::GetLastError();
            if (error != ERROR_ACCESS_DENIED) {
                throw std::system_error(static_cast<int>(error),
                                        std::system_category(), "TerminateProcess");
            }
        }
        return waitForExit(process);
    }

} // namespace kc::common::platform
