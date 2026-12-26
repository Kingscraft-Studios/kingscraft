#pragma once

#include "engine/Core/Config/Constants.hpp"

// VMA requires its version macro to use major * 1'000'000 + minor * 1'000
// form, and it controls #if checks across both declaration and implementation
// halves of the header. Deriving it from Constants.hpp keeps VMA, Vulkan and
// shaderc on the exact same API version.
#define VMA_VULKAN_VERSION (KC_VULKAN_VERSION_MAJOR * 1000000 + KC_VULKAN_VERSION_MINOR * 1000)

#include <vma.h>
