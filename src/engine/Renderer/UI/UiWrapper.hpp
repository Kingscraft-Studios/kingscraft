#pragma once

#include <vulkan/vulkan.h>

#include "engine/Renderer/UI/Engine/UiEngine.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Engine/UiTextureHandle.hpp"
#include "engine/Renderer/UI/Elements/UiElement.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Input/CursorType.hpp"
#include "engine/Util/SharedPtr.hpp"
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstdint>

namespace kc::engine {

    class Device;
    class DescriptorManager;
    class TextureCacheManager;


    class UiWrapper {
    public:
        UiWrapper();
        ~UiWrapper();

        void init(Device& device, DescriptorManager& descriptorManager,
                  TextureCacheManager& textureCacheManager, VkExtent2D extent);
        void shutdown();
        void update(double deltaTime);
        void resize(int width, int height);
        VkExtent2D getExtent() const {
            std::lock_guard<std::recursive_mutex> lock(uiMutex_);
            return {static_cast<uint32_t>(width_), static_cast<uint32_t>(height_)};
        }
        void onMouseMove(double x, double y);
        void onMouseButton(int button, int action, int mods, double x, double y);
        using ScrollCallback = std::function<void(double, double)>;
        void onScroll(double dx, double dy);
        void setScrollCallback(ScrollCallback cb);
        void onKey(int key, int action);
        void onChar(unsigned int codepoint);

        // Raw key/char input switch (disabled by default). The UI ignores
        // key/char events until an element or screen enables them.
        void setRawKeyCharEnabled(bool enabled);
        bool isRawKeyCharEnabled() const;
        // Element-focused variant used by UiElement::setRawKeyCharEnabled:
        // acquiring focus clears any previous target, releasing only clears
        // the switch when the current owner is the one releasing it.
        void setRawKeyCharEnabledFor(UiElement* element, bool enabled);
        bool isRawKeyCharEnabledFor(const UiElement* element) const;

        // Builds this frame's UI vertex batch on the host. Must be called before
        // the frame's render pass is recorded.
        void build();
        // Issues the UI draws inside the already-recording world/menu pass.
        void render(VkCommandBuffer cmdBuffer, VkRenderPass renderPass, uint32_t frameIndex);

        void addElement(UiElement* element);
        void removeElement(UiElement* element);
        void registerButtonHandler(std::string name, std::function<void()> handler);

        // Style system — delegates to engine
        //
        // createStyle() returns a handle that releases its pool slot when the
        // owning object dies. Use it for anything attached to a screen or
        // overlay.
        UiStyleHandle createStyle(const UiStyle& style);
        // Registers a style that lives until the engine shuts down. Only for
        // process-wide registrations (e.g. MainMenuScreen statics) whose handles
        // must not be destroyed during screen teardown.
        uint32_t registerPinnedStyle(const UiStyle& style);
        void releaseStyle(uint32_t index);
        void updateStyle(uint32_t index, const UiStyle& style);
        void updateStylePool();
        void markDirty(uint32_t elementId);

        // Direct UI textures (RGBA data). Returns an RAII handle; the texture is
        // uploaded/owned by the UI renderer (render-thread resource).
        UiTextureHandle createUiTexture(const void* rgba, uint32_t width, uint32_t height);
        bool updateUiTexture(const UiTextureHandle& handle, const void* rgba, uint32_t width, uint32_t height);
        void releaseUiTexture(uint32_t index);

        // Debug editing mode — delegates to engine
        void setDebugMode(bool on);
        bool isDebugModeOn() const;
        void logSelectedElementPosition();

        // Cross-thread UI mutation. The UI layer is owned by the render thread
        // but is mutated by the game thread (screen init/cleanup, FPS text) and
        // the input thread (key/scroll shortcuts). All public methods lock this
        // mutex so element/engine state is never accessed concurrently.
        void lockUI() const { uiMutex_.lock(); }
        void unlockUI() const { uiMutex_.unlock(); }

    private:
        void updateCursorType(glm::vec2 point);

        bool initialized_ = false;
        int width_ = 0;
        int height_ = 0;
        glm::vec2 lastMousePosition_{0.0f};
        bool hasMousePosition_ = false;
        CursorType requestedCursorType_ = CursorType::Count;
        uint64_t frameIndex_ = 0;

        Ptr<UiEngine> engine_;
        // Shared lifetime token for UiStyleHandle. Reset in shutdown(), which
        // makes any handle that outlives the UI a harmless no-op.
        SharedPtr<UiStyleRegistry> styleRegistry_;
        SharedPtr<UiTextureRegistry> textureRegistry_;
        std::vector<UiElement*> elements_;
        UiElement* rawInputTarget_ = nullptr;

        VkRenderPass currentRenderPass_ = VK_NULL_HANDLE;
        std::unordered_map<std::string, std::function<void()>> buttonHandlers_;
        ScrollCallback scrollCallback_;
        mutable std::recursive_mutex uiMutex_;
    };

    // RAII guard for mutating UI elements from a non-render thread.
    class UiGuard {
    public:
        explicit UiGuard(const UiWrapper& ui) : ui_(ui) { ui_.lockUI(); }
        ~UiGuard() { ui_.unlockUI(); }
        UiGuard(const UiGuard&) = delete;
        UiGuard& operator=(const UiGuard&) = delete;

    private:
        const UiWrapper& ui_;
    };

} // namespace kc::engine
