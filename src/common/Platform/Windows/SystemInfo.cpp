#include "common/Platform/SystemInfo.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>

namespace kc::common::platform {
    namespace {
        std::string windowsVersion() {
            using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);

            HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
            if (ntdll != nullptr) {
                const auto function = reinterpret_cast<RtlGetVersionFn>(
                    ::GetProcAddress(ntdll, "RtlGetVersion"));
                if (function != nullptr) {
                    OSVERSIONINFOW info{};
                    info.dwOSVersionInfoSize = sizeof(info);
                    if (function(&info) == 0) {
                        return std::to_string(info.dwMajorVersion) + "." +
                               std::to_string(info.dwMinorVersion) + " (build " +
                               std::to_string(info.dwBuildNumber) + ")";
                    }
                }
            }

            return "unknown";
        }

        std::string architectureName() {
            SYSTEM_INFO info{};
            ::GetNativeSystemInfo(&info);

            switch (info.wProcessorArchitecture) {
                case PROCESSOR_ARCHITECTURE_AMD64:
                    return "x86_64";
                case PROCESSOR_ARCHITECTURE_INTEL:
                    return "x86";
#if defined(PROCESSOR_ARCHITECTURE_ARM64)
                case PROCESSOR_ARCHITECTURE_ARM64:
                    return "arm64";
#endif
                default:
                    return "unknown";
            }
        }
    }

    SystemInfo systemInfo() {
        return SystemInfo{"Windows", windowsVersion(), architectureName()};
    }

} // namespace kc::common::platform
