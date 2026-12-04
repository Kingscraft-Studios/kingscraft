cmake_minimum_required(VERSION 3.31)
project(kingscraft)

set(CMAKE_CXX_STANDARD 20)
add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter)
set(CMAKE_EXE_LINKER_FLAGS "-static-libgcc -static-libstdc++")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "-s ${CMAKE_EXE_LINKER_FLAGS}")

add_definitions(-DGLFW_STATIC)


# Shared code used by both the Engine and Watchdog
include_directories(include/Common)
# Engine
include_directories(include/Engine)
# Watchdog
include_directories(include/Watchdog)

# Rest of the Project Libraries Includes
include_directories(libs/glfw/include)
include_directories(libs/glm)
include_directories(libs/vulkan/include)
include_directories(libs/stb)
include_directories(libs/FastNoiseLite)
include_directories(libs/json)

set(GLFW_LIBRARY_TYPE "SHARED" CACHE STRING "" FORCE)
add_subdirectory(libs/glfw)

# Emit a single shared library named libglfw.so (no ABI version suffix)
set_property(TARGET glfw PROPERTY VERSION)
set_property(TARGET glfw PROPERTY SOVERSION)

# Vendored libshaderc (GLSL -> SPIR-V), built as a shared library
set(SHADERC_SKIP_TESTS ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_EXAMPLES ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_EXECUTABLES ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_INSTALL ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_COPYRIGHT_CHECK ON CACHE BOOL "" FORCE)
set(SHADERC_ENABLE_WERROR_COMPILE OFF CACHE BOOL "" FORCE)
set(SHADERC_ENABLE_HLSL OFF CACHE BOOL "" FORCE)

set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)

set(SPIRV_SKIP_TESTS ON CACHE BOOL "" FORCE)
set(SPIRV_SKIP_EXECUTABLES ON CACHE BOOL "" FORCE)
set(SPIRV_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)

add_subdirectory(libs/shaderc EXCLUDE_FROM_ALL)

# Build/emit a single shared library named libshaderc.so (no ABI version suffix)
set_target_properties(shaderc_shared PROPERTIES OUTPUT_NAME shaderc)

add_subdirectory(libs/KCLink)

# Project Sources. CONFIGURE_DEPENDS re-runs the glob when files are added or
# removed, so a new .cpp is picked up by the next build without a manual
# `cmake -B ...` reconfigure.
file(GLOB_RECURSE SOURCE_FILES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE HEADER_FILES CONFIGURE_DEPENDS include/*.hpp)

# Platform implementations are selected explicitly so only one OS backend is
# compiled. Shared platform sources stay directly in src/Common/Platform; the
# OS-specific backends live in Linux/ and Windows/.
list(FILTER SOURCE_FILES EXCLUDE REGEX "(^|/)src/Common/Platform/")
file(GLOB COMMON_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Common/Platform/*.cpp)
if(WIN32)
    file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS src/Common/Platform/Windows/*.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS src/Common/Platform/Linux/*.cpp)
else()
    message(FATAL_ERROR "Unsupported platform: only Linux and Windows are supported")
endif()
list(APPEND SOURCE_FILES ${COMMON_PLATFORM_SOURCES} ${PLATFORM_SOURCES})

add_executable(kingscraft
        ${SOURCE_FILES}
        ${HEADER_FILES}
)

target_link_directories(kingscraft PRIVATE)

target_link_libraries(kingscraft
        PRIVATE glfw
        PRIVATE vulkan
        PRIVATE shaderc_shared
        PRIVATE KCLink
        PRIVATE pthread
        PRIVATE dl
)

# Find the copied libshaderc.so next to the executable at runtime
set_target_properties(kingscraft PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH TRUE
)

add_custom_command(TARGET kingscraft POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:shaderc_shared>
        $<TARGET_FILE_DIR:kingscraft>
)

# Ship libglfw.so next to the executable (resolved via the $ORIGIN rpath)
add_custom_command(TARGET kingscraft POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:glfw>
        $<TARGET_FILE_DIR:kingscraft>
)

# Ship libKCLink.so next to the executable
add_custom_command(TARGET kingscraft POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:KCLink>
        $<TARGET_FILE_DIR:kingscraft>
)

# Refresh the runtime resource tree on every build. This used to be POST_BUILD on
# kingscraft, so editing only a shader/texture/model (nothing that relinks) left
# the build-dir copy stale; the game then hashed the old shader text and reused
# cached SPIR-V. An ALL target runs regardless of whether anything links.
add_custom_target(copy_resources ALL
        COMMAND ${CMAKE_COMMAND} -E remove_directory
                ${CMAKE_CURRENT_BINARY_DIR}/resources
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_SOURCE_DIR}/resources
                ${CMAKE_CURRENT_BINARY_DIR}/resources
        COMMENT "Refreshing runtime resources"
        VERBATIM
)
add_dependencies(kingscraft copy_resources)
