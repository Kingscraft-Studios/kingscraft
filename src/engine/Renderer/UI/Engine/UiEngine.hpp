#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorManager.hpp"
#include "engine/Renderer/UI/Engine/UiBatchQueue.hpp"
#include "engine/Renderer/UI/Engine/UiFontAtlas.hpp"
#include "engine/Renderer/UI/Engine/UiRenderer.hpp"
#include "engine/Renderer/UI/Debug/UiDebugEditor.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace kc::engine {

    class UiElement;

    class UiEngine {
    public:
        UiEngine(Device& device, DescriptorManager& descriptorManager,
                 const TextureBinding& blockTextures, VkExtent2D extent);
        ~UiEngine();

        UiEngine(const UiEngine&) = delete;
        UiEngine& operator=(const UiEngine&) = delete;

        void init();
        void shutdown();
        void resize(VkExtent2D extent);

        // Frame lifecycle
        void beginFrame();
        // Uploads any pending style data and makes sure the renderer has the
        // font atlas. Host-side only; call before the render pass starts.
        void buildFrame();
        // Draws the batched UI into the currently bound render pass.
        void render(VkCommandBuffer cmd, uint32_t frameIndex);

        // Draw commands
        void addQuad(const UiVertex verts[4], const uint32_t indices[6]);

        // Font access
        bool loadFont(const std::string& ttfPath, const std::string& name);
        const UiFontAtlas::Glyph* getGlyph(const std::string& font, char32_t codepoint) const;

        // Style SSBO upload
        void uploadStylePool(const void* data, uint32_t count);
        void uploadElementStyles(const void* data, uint32_t firstElement, uint32_t count);

        // Direct UI textures (RGBA). Call from render thread (or while UI is locked / during render build).
        uint32_t createUiTexture(const void* rgba, uint32_t width, uint32_t height);
        bool updateUiTexture(uint32_t index, const void* rgba, uint32_t width, uint32_t height);
        void releaseUiTexture(uint32_t index);

        // Style system
        static constexpr uint32_t INVALID_STYLE_SLOT = 0xFFFFFFFFu;

        // Registers a style and returns its pool slot, or INVALID_STYLE_SLOT
        // when the fixed-size pool is exhausted. Freed slots are recycled.
        uint32_t registerStyle(const UiStyle& style);
        // Returns a slot to the pool and blanks it. Slot 0 is reserved.
        void releaseStyle(uint32_t index);
        void updateStyle(uint32_t index, const UiStyle& style);
        void markDirty(uint32_t elementId, int styleIndex = -1);
        void updateStylePool();
        uint32_t allocateElementId();
        void setElementStyle(uint32_t id, uint32_t styleIndex);

        // True when this style paints every fragment of its quad with alpha 1.
        // Font, texture and rounded-rect styles are never assumed opaque.
        bool isStyleOpaque(uint32_t styleIndex) const;

        // Raw key/char input — UI only reacts while enabled. Elements opt in
        // when they acquire input focus and opt out when they lose it.
        void setRawKeyCharEnabled(bool enabled);
        bool isRawKeyCharEnabled() const { return rawKeyCharEnabled_; }

        // Debug editing mode — forwards to UiDebugEditor
        void setDebugMode(bool on);
        bool isDebugModeOn() const;
        CursorType getDebugCursorType() const;
        void logSelectedElementPosition();
        void handleDebugMouseMove(float x, float y, const std::vector<UiElement*>& elements, float parentW, float parentH);
        void handleDebugMouseButton(int button, int action, float x, float y, const std::vector<UiElement*>& elements);
        void renderDebugOverlays(const std::vector<UiElement*>& elements);
        void onElementRemoved(UiElement* element);

        // Subsystem access (for advanced use)
        UiFontAtlas& getFontAtlas() { return *fontAtlas_; }
        UiBatchQueue& getBatchQueue() { return *batchQueue_; }
        UiRenderer& getRenderer() { return *renderer_; }

    private:
        void uploadPendingStyles();
        void rebuildGpuStylePool();

        Device& device_;
        DescriptorManager& descriptorManager_;
        const TextureBinding* blockTextures_ = nullptr;
        VkExtent2D extent_;

        Ptr<UiBatchQueue> batchQueue_;
        Ptr<UiFontAtlas> fontAtlas_;
        Ptr<UiRenderer> renderer_;

        bool initialized_ = false;
        bool rawKeyCharEnabled_ = false;

        // Style system state
        uint32_t nextElementId_ = 0;
        std::vector<GpuStyle> sourceStylePool_;
        std::vector<GpuStyle> gpuStylePool_;
        std::vector<uint32_t> sourceToGpuStyle_;
        // Slots returned by releaseStyle(), ready to be handed out again.
        // Slot 0 is reserved as the transparent fallback and never enters it.
        std::vector<uint32_t> freeStyleSlots_;
        // Parallel to sourceStylePool_: whether each slot currently has an owner.
        std::vector<bool> styleSlotAllocated_;
        std::vector<uint32_t> elementStyles_;
        std::vector<uint32_t> gpuElementStyles_;
        std::vector<bool> styleDirty_;
        uint32_t firstDirty_ = UiRenderer::MAX_ELEMENTS;
        uint32_t lastDirty_ = 0;
        bool styleSnapshotDirty_ = true;

        Ptr<UiDebugEditor> debugEditor_;
    };

} // namespace kc::engine
