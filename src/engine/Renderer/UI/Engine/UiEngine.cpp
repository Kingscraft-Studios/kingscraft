#include "engine/Renderer/UI/Engine/UiEngine.hpp"
#include "engine/Renderer/UI/Engine/UiStylePoolCache.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    UiEngine::UiEngine(Device& device, DescriptorManager& descriptorManager,
                       const TextureBinding& blockTextures, VkExtent2D extent)
        : device_(device),
          descriptorManager_(descriptorManager),
          blockTextures_(&blockTextures),
          extent_(extent) {
        sourceStylePool_.reserve(UiRenderer::MAX_STYLES);
        // Slot 0 is a permanently reserved fully transparent style. Invalid
        // UiStyleHandles (and elements left pointing at a released slot) resolve
        // here, so the vertex shader always reads a valid entry.
        UiStyle fallback;
        fallback.color1 = glm::vec4(0.0f);
        sourceStylePool_.push_back(fallback.toGpu());
        styleSlotAllocated_.push_back(true);
        sourceToGpuStyle_.push_back(0);

        elementStyles_.resize(UiRenderer::MAX_ELEMENTS, 0);
        gpuElementStyles_.resize(UiRenderer::MAX_ELEMENTS, 0);
        styleDirty_.resize(UiRenderer::MAX_ELEMENTS, false);
    }

    UiEngine::~UiEngine() {
        shutdown();
    }

    void UiEngine::init() {
        if (initialized_) return;

        batchQueue_ = MakePtr<UiBatchQueue>(device_);
        fontAtlas_ = MakePtr<UiFontAtlas>(device_);
        renderer_ = MakePtr<UiRenderer>(device_, descriptorManager_, *blockTextures_, extent_);

        renderer_->init();
        initialized_ = true;
    }

    void UiEngine::shutdown() {
        if (!initialized_) return;

        renderer_->shutdown();
        renderer_.reset();
        fontAtlas_.reset();
        batchQueue_.reset();

        initialized_ = false;
    }

    void UiEngine::resize(VkExtent2D extent) {
        extent_ = extent;
        if (initialized_) {
            renderer_->resize(extent);
        }
    }

    void UiEngine::beginFrame() {
        batchQueue_->begin();
    }

    void UiEngine::buildFrame() {
        if (!initialized_) return;

        if (fontAtlas_->isReady() && !renderer_->hasFontAtlas()) {
            renderer_->setFontAtlas(fontAtlas_->getImageView(), fontAtlas_->getSampler());
        }

        uploadPendingStyles();
    }

    void UiEngine::render(VkCommandBuffer cmd, uint32_t frameIndex) {
        if (!initialized_) return;
        renderer_->render(cmd, *batchQueue_, frameIndex);
    }

    void UiEngine::addQuad(const UiVertex verts[4], const uint32_t indices[6]) {
        batchQueue_->addQuad(verts, indices);
    }

    bool UiEngine::loadFont(const std::string& ttfPath, const std::string& name) {
        return fontAtlas_->loadFont(ttfPath, name);
    }

    const UiFontAtlas::Glyph* UiEngine::getGlyph(const std::string& font, char32_t codepoint) const {
        return fontAtlas_->getGlyph(font, codepoint);
    }

    void UiEngine::uploadStylePool(const void* data, uint32_t count) {
        if (initialized_) renderer_->uploadStylePool(data, count);
    }

    void UiEngine::uploadElementStyles(const void* data, uint32_t firstElement, uint32_t count) {
        if (initialized_) renderer_->uploadElementStyles(data, firstElement, count);
    }

    uint32_t UiEngine::createUiTexture(const void* rgba, uint32_t width, uint32_t height) {
        if (!initialized_ || !renderer_) return 0xFFFFFFFFu;
        return renderer_->createUiTexture(rgba, width, height);
    }

    bool UiEngine::updateUiTexture(uint32_t index, const void* rgba, uint32_t width, uint32_t height) {
        return initialized_ && renderer_ && renderer_->updateUiTexture(index, rgba, width, height);
    }

    void UiEngine::releaseUiTexture(uint32_t index) {
        if (initialized_ && renderer_) renderer_->releaseUiTexture(index);
    }

    // ---- Style System ----

    uint32_t UiEngine::registerStyle(const UiStyle& style) {
        uint32_t index;
        if (!freeStyleSlots_.empty()) {
            index = freeStyleSlots_.back();
            freeStyleSlots_.pop_back();
            sourceStylePool_[index] = style.toGpu();
            styleSlotAllocated_[index] = true;
        } else {
            if (sourceStylePool_.size() >= UiRenderer::MAX_STYLES) {
                static bool warned = false;
                if (!warned) {
                    warned = true;
                    LogUtils::warn(ThreadName::Renderer, "UI", "UI style pool exhausted (UiRenderer::MAX_STYLES); style not registered");
                }
                return INVALID_STYLE_SLOT;
            }
            index = static_cast<uint32_t>(sourceStylePool_.size());
            sourceStylePool_.push_back(style.toGpu());
            styleSlotAllocated_.push_back(true);
            sourceToGpuStyle_.push_back(0);
        }
        styleSnapshotDirty_ = true;
        return index;
    }

    void UiEngine::releaseStyle(uint32_t index) {
        // Slot 0 is the permanent fallback and cannot be released.
        if (index == 0 || index >= sourceStylePool_.size()) return;
        if (!styleSlotAllocated_[index]) return;

        // Blank the slot before recycling it: an element that still stores this
        // index must draw nothing rather than the next owner's style.
        UiStyle fallback;
        fallback.color1 = glm::vec4(0.0f);
        sourceStylePool_[index] = fallback.toGpu();
        styleSlotAllocated_[index] = false;
        freeStyleSlots_.push_back(index);
        styleSnapshotDirty_ = true;
    }

    void UiEngine::updateStyle(uint32_t index, const UiStyle& style) {
        if (index >= sourceStylePool_.size()) return;
        sourceStylePool_[index] = style.toGpu();
        styleSnapshotDirty_ = true;
    }

    void UiEngine::updateStylePool() {
        styleSnapshotDirty_ = true;
    }

    // Only a style that leaves every fragment fully opaque can hide the elements
    // drawn before it. Solid is the obvious case; a gradient only qualifies when
    // both ends are opaque. Rounded rects have transparent corners, a font pass
    // only covers glyph pixels, and texture alpha is unknown, so those are never
    // treated as covers.
    bool UiEngine::isStyleOpaque(uint32_t styleIndex) const {
        if (styleIndex >= sourceStylePool_.size()) return false;
        const GpuStyle& style = sourceStylePool_[styleIndex];
        const int mode = static_cast<int>(style.params.x);
        if (mode == static_cast<int>(RenderMode::Solid)) {
            return style.color1.a >= 1.0f;
        }
        if (mode == static_cast<int>(RenderMode::GradientLinear) ||
            mode == static_cast<int>(RenderMode::GradientRadial)) {
            return style.color1.a >= 1.0f && style.color2.a >= 1.0f;
        }
        return false;
    }

    void UiEngine::markDirty(uint32_t elementId, int styleIndex) {
        if (elementId >= UiRenderer::MAX_ELEMENTS) return;
        if (styleIndex >= 0) elementStyles_[elementId] = static_cast<uint32_t>(styleIndex);
        if (!styleDirty_[elementId]) {
            styleDirty_[elementId] = true;
            firstDirty_ = std::min(firstDirty_, elementId);
            lastDirty_ = std::max(lastDirty_, elementId + 1);
        }
    }

    void UiEngine::setElementStyle(uint32_t id, uint32_t styleIndex) {
        if (id < UiRenderer::MAX_ELEMENTS) {
            elementStyles_[id] = styleIndex;
            styleDirty_[id] = true;
            firstDirty_ = std::min(firstDirty_, id);
            lastDirty_ = std::max(lastDirty_, id + 1);
        }
    }

    uint32_t UiEngine::allocateElementId() {
        return nextElementId_++;
    }

    void UiEngine::uploadPendingStyles() {
        const bool rebuildElementMapping = styleSnapshotDirty_;
        if (styleSnapshotDirty_) {
            rebuildGpuStylePool();
            if (!gpuStylePool_.empty()) {
                uploadStylePool(gpuStylePool_.data(), static_cast<uint32_t>(gpuStylePool_.size()));
            }
            styleSnapshotDirty_ = false;
        }

        if (rebuildElementMapping) {
            UiStylePoolCache::remapElementStyles(elementStyles_, sourceToGpuStyle_, gpuElementStyles_);
            uploadElementStyles(gpuElementStyles_.data(), 0, UiRenderer::MAX_ELEMENTS);
            std::fill(styleDirty_.begin(), styleDirty_.end(), false);
            firstDirty_ = UiRenderer::MAX_ELEMENTS;
            lastDirty_ = 0;
        } else if (firstDirty_ < lastDirty_) {
            uint32_t uploadCount = lastDirty_ - firstDirty_;
            UiStylePoolCache::remapElementStyleRange(elementStyles_, sourceToGpuStyle_, gpuElementStyles_, firstDirty_, lastDirty_);
            uploadElementStyles(&gpuElementStyles_[firstDirty_], firstDirty_, uploadCount);
            for (uint32_t i = firstDirty_; i < lastDirty_; i++) {
                styleDirty_[i] = false;
            }
            firstDirty_ = UiRenderer::MAX_ELEMENTS;
            lastDirty_ = 0;
        }
    }

    void UiEngine::rebuildGpuStylePool() {
        UiStylePoolCache::GpuStylePoolSnapshot snapshot = UiStylePoolCache::buildGpuStylePoolSnapshot(sourceStylePool_, styleSlotAllocated_);
        gpuStylePool_ = std::move(snapshot.styles);
        sourceToGpuStyle_ = std::move(snapshot.sourceToGpu);
    }

    // ---- Raw Key/Char Input ----

    void UiEngine::setRawKeyCharEnabled(bool enabled) {
        rawKeyCharEnabled_ = enabled;
    }

    // ---- Debug Editing Mode ----

    void UiEngine::setDebugMode(bool on) {
        if (!debugEditor_) debugEditor_ = MakePtr<UiDebugEditor>(*this);
        debugEditor_->setEnabled(on);
        if (!on) {
            onElementRemoved(nullptr);
        }
    }

    bool UiEngine::isDebugModeOn() const {
        return debugEditor_ && debugEditor_->isEnabled();
    }

    CursorType UiEngine::getDebugCursorType() const {
        return debugEditor_ ? debugEditor_->getCursorType() : CursorType::Arrow;
    }

    void UiEngine::logSelectedElementPosition() {
        if (debugEditor_) debugEditor_->logElementState();
    }

    void UiEngine::handleDebugMouseMove(float x, float y, const std::vector<UiElement*>& elements, float parentW, float parentH) {
        if (debugEditor_) debugEditor_->onMouseMove(x, y, elements, parentW, parentH);
    }

    void UiEngine::handleDebugMouseButton(int button, int action, float x, float y, const std::vector<UiElement*>& elements) {
        if (debugEditor_) debugEditor_->onMouseButton(button, action, x, y, elements);
    }

    void UiEngine::renderDebugOverlays(const std::vector<UiElement*>& elements) {
        (void)elements;
        if (debugEditor_) debugEditor_->renderOverlays();
    }

    void UiEngine::onElementRemoved(UiElement* element) {
        if (debugEditor_) debugEditor_->onElementRemoved(element);
    }

} // namespace kc::engine
