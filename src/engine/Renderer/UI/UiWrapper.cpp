#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Util/SharedPtr.hpp"
#include "engine/Util/WeakPtr.hpp"
#include "engine/Renderer/UI/Elements/UiButton.hpp"
#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorManager.hpp"
#include "engine/Renderer/Texture/TextureCacheManager.hpp"
#include "engine/Bus/MessageBus.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"

namespace kc::engine {

    UiWrapper::UiWrapper() {
    }

    UiWrapper::~UiWrapper() {
        shutdown();
    }

    void UiWrapper::init(Device& device, DescriptorManager& descriptorManager,
                         TextureCacheManager& textureCacheManager, VkExtent2D extent) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (initialized_) return;

        width_ = static_cast<int>(extent.width);
        height_ = static_cast<int>(extent.height);

        engine_ = MakePtr<UiEngine>(
            device, descriptorManager, textureCacheManager.getBlockTextures(), extent);
        engine_->init();

        engine_->loadFont("resources/fonts/Arial.ttf", "default");

        if (!styleRegistry_) {
            styleRegistry_ = MakeSharedPtr<UiStyleRegistry>(
                [this](uint32_t slot) { releaseStyle(slot); },
                [this](uint32_t slot, const UiStyle& style) { updateStyle(slot, style); });
        }
        if (!textureRegistry_) {
            textureRegistry_ = MakeSharedPtr<UiTextureRegistry>(
                [this](uint32_t slot) { releaseUiTexture(slot); });
        }

        initialized_ = true;
    }

    void UiWrapper::shutdown() {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        // Drop registries first: handles that outlive the UI then expire
        // instead of calling back into a torn-down engine.
        styleRegistry_.reset();
        textureRegistry_.reset();
        if (!initialized_) return;
        for (auto* element : elements_) {
            element->ui_ = nullptr;
        }
        elements_.clear();
        rawInputTarget_ = nullptr;
        engine_->shutdown();
        engine_.reset();
        initialized_ = false;
    }

    void UiWrapper::update(double deltaTime) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        (void)deltaTime;
    }

    void UiWrapper::resize(int width, int height) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        width_ = width;
        height_ = height;
        if (engine_) {
            engine_->resize({static_cast<uint32_t>(width), static_cast<uint32_t>(height)});
        }
        for (auto* element : elements_) {
            element->updateLayout(static_cast<float>(width), static_cast<float>(height));
        }
        if (hasMousePosition_) updateCursorType(lastMousePosition_);
    }

    void UiWrapper::onMouseMove(double x, double y) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return;
        lastMousePosition_ = {static_cast<float>(x), static_cast<float>(y)};
        hasMousePosition_ = true;

        if (engine_->isDebugModeOn()) {
            engine_->handleDebugMouseMove(
                static_cast<float>(x), static_cast<float>(y),
                elements_, static_cast<float>(width_), static_cast<float>(height_));
            updateCursorType(lastMousePosition_);
            return;
        }

        // Normal mode: button hover state updates
        const glm::vec2 point(static_cast<float>(x), static_cast<float>(y));
        for (auto* element : elements_) {
            auto* button = dynamic_cast<UiButton*>(element);
            if (button) {
                bool prevHover = button->isHovered();
                button->setHovered(button->containsPoint(point));
                if (prevHover != button->isHovered()) {
                    markDirty(button->getElementId());
                }
            }
        }
        updateCursorType(point);
    }

    void UiWrapper::onMouseButton(int button, int action, int mods, double x, double y) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return;
        lastMousePosition_ = {static_cast<float>(x), static_cast<float>(y)};
        hasMousePosition_ = true;

        if (engine_->isDebugModeOn()) {
            engine_->handleDebugMouseButton(
                button, action,
                static_cast<float>(x), static_cast<float>(y),
                elements_);
            updateCursorType(lastMousePosition_);
            return;
        }

        glm::vec2 point(static_cast<float>(x), static_cast<float>(y));
        updateCursorType(point);

        // Normal mode: mouse hooks go to the topmost element under the cursor,
        // so an element can acquire raw key/char focus on click.
        for (auto it = elements_.rbegin(); it != elements_.rend(); ++it) {
            UiElement* element = *it;
            if (element->containsPoint(point)) {
                element->onMouseButton(button, action, mods, point);
                break;
            }
        }

        // Normal mode: button click handling
        if (button != 0 || action != 1) return;

        for (auto it = elements_.rbegin(); it != elements_.rend(); ++it) {
            auto* btn = dynamic_cast<UiButton*>(*it);
            if (btn && btn->containsPoint(point)) {
                btn->click();
                std::string name = btn->getHandlerName();
                if (!name.empty()) {
                    auto handlerIt = buttonHandlers_.find(name);
                    if (handlerIt != buttonHandlers_.end()) {
                        handlerIt->second();
                    }
                }
                return;
            }
        }
    }

    void UiWrapper::onScroll(double dx, double dy) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (scrollCallback_) scrollCallback_(dx, dy);
    }

    void UiWrapper::onKey(int key, int action) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_ || !engine_->isRawKeyCharEnabled() || !rawInputTarget_) return;
        rawInputTarget_->onKey(key, action);
    }

    void UiWrapper::onChar(unsigned int codepoint) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_ || !engine_->isRawKeyCharEnabled() || !rawInputTarget_) return;
        rawInputTarget_->onChar(codepoint);
    }

    void UiWrapper::setRawKeyCharEnabled(bool enabled) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!enabled && rawInputTarget_) {
            rawInputTarget_->onRawKeyCharLost();
            rawInputTarget_ = nullptr;
        }
        if (engine_) engine_->setRawKeyCharEnabled(enabled);
    }

    bool UiWrapper::isRawKeyCharEnabled() const {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        return engine_ && engine_->isRawKeyCharEnabled();
    }

    void UiWrapper::setRawKeyCharEnabledFor(UiElement* element, bool enabled) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!element || !engine_) return;
        if (enabled) {
            if (rawInputTarget_ && rawInputTarget_ != element) {
                rawInputTarget_->onRawKeyCharLost();
            }
            rawInputTarget_ = element;
            engine_->setRawKeyCharEnabled(true);
        } else {
            if (rawInputTarget_ != element) return;
            rawInputTarget_ = nullptr;
            element->onRawKeyCharLost();
            engine_->setRawKeyCharEnabled(false);
        }
    }

    bool UiWrapper::isRawKeyCharEnabledFor(const UiElement* element) const {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        return element && engine_ && engine_->isRawKeyCharEnabled() &&
               rawInputTarget_ == element;
    }

    void UiWrapper::build() {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return;

        engine_->beginFrame();

        // A visible opaque quad that fills the frame hides everything registered
        // before it, and the UI is one painter's-order batch: those elements can
        // be skipped entirely instead of generating vertices that would only be
        // overdraw. Debug editing intentionally draws every element so hidden
        // ones can still be inspected and selected.
        std::size_t first = 0;
        if (!engine_->isDebugModeOn()) {
            for (std::size_t i = elements_.size(); i-- > 0;) {
                if (elements_[i]->occludesBelow(*engine_)) {
                    first = i;
                    break;
                }
            }
        }

        for (std::size_t i = first; i < elements_.size(); ++i) {
            elements_[i]->render(*engine_);
        }

        if (engine_->isDebugModeOn()) {
            engine_->renderDebugOverlays(elements_);
        }

        engine_->buildFrame();
    }

    void UiWrapper::render(VkCommandBuffer cmdBuffer, VkRenderPass renderPass, uint32_t frameIndex) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return;

        if (renderPass != currentRenderPass_) {
            currentRenderPass_ = renderPass;
            engine_->getRenderer().setTargetRenderPass(renderPass);
        }

        engine_->render(cmdBuffer, frameIndex);
    }

    void UiWrapper::addElement(UiElement* element) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        element->ui_ = this;
        // New screen and overlay elements join the current layout immediately;
        // future resize events will update them through resize() as usual.
        element->updateLayout(static_cast<float>(width_), static_cast<float>(height_));
        uint32_t id = engine_->allocateElementId();
        element->setElementId(id);
        engine_->setElementStyle(id, element->getStyleIndex());
        elements_.push_back(element);
        if (hasMousePosition_) updateCursorType(lastMousePosition_);
    }

    void UiWrapper::removeElement(UiElement* element) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        auto it = std::find(elements_.begin(), elements_.end(), element);
        if (it != elements_.end()) {
            if (rawInputTarget_ == element) {
                rawInputTarget_ = nullptr;
                if (engine_) engine_->setRawKeyCharEnabled(false);
            }
            element->ui_ = nullptr;
            elements_.erase(it);
        }
        if (engine_) engine_->onElementRemoved(element);
        if (hasMousePosition_) updateCursorType(lastMousePosition_);
    }

    void UiWrapper::markDirty(uint32_t elementId) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return;
        int styleIndex = -1;
        for (auto* element : elements_) {
            if (element->getElementId() == elementId) {
                styleIndex = static_cast<int>(element->getActiveStyleIndex());
                break;
            }
        }
        engine_->markDirty(elementId, styleIndex);
    }

    void UiWrapper::registerButtonHandler(std::string name, std::function<void()> handler) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        buttonHandlers_[name] = std::move(handler);
    }

    void UiWrapper::setScrollCallback(ScrollCallback cb) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        scrollCallback_ = std::move(cb);
    }

    UiStyleHandle UiWrapper::createStyle(const UiStyle& style) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_ || !styleRegistry_) return {};
        const uint32_t slot = engine_->registerStyle(style);
        if (slot == UiEngine::INVALID_STYLE_SLOT) return {};
        return UiStyleHandle(MakeWeakPtr(styleRegistry_), slot);
    }

    uint32_t UiWrapper::registerPinnedStyle(const UiStyle& style) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_) return 0;
        const uint32_t slot = engine_->registerStyle(style);
        return slot == UiEngine::INVALID_STYLE_SLOT ? 0u : slot;
    }

    void UiWrapper::releaseStyle(uint32_t index) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->releaseStyle(index);
    }

    void UiWrapper::updateStyle(uint32_t index, const UiStyle& style) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->updateStyle(index, style);
    }

    void UiWrapper::updateStylePool() {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->updateStylePool();
    }

    UiTextureHandle UiWrapper::createUiTexture(const void* rgba, uint32_t width, uint32_t height) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_ || !textureRegistry_) return {};
        const uint32_t slot = engine_->createUiTexture(rgba, width, height);
        if (slot == 0xFFFFFFFFu) return {};
        return UiTextureHandle(MakeWeakPtr(textureRegistry_), slot);
    }

    bool UiWrapper::updateUiTexture(const UiTextureHandle& handle, const void* rgba, uint32_t width, uint32_t height) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (!engine_ || !handle.valid()) return false;
        return engine_->updateUiTexture(handle.index(), rgba, width, height);
    }

    void UiWrapper::releaseUiTexture(uint32_t index) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->releaseUiTexture(index);
    }

    void UiWrapper::setDebugMode(bool on) {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->setDebugMode(on);
        if (!hasMousePosition_ || !engine_) return;

        if (on) {
            engine_->handleDebugMouseMove(lastMousePosition_.x, lastMousePosition_.y,
                elements_, static_cast<float>(width_), static_cast<float>(height_));
            updateCursorType(lastMousePosition_);
        } else {
            onMouseMove(lastMousePosition_.x, lastMousePosition_.y);
        }
    }

    void UiWrapper::updateCursorType(glm::vec2 point) {
        if (!engine_) return;

        CursorType cursorType = CursorType::Count;
        if (engine_->isDebugModeOn()) {
            cursorType = engine_->getDebugCursorType();
        } else {
            for (auto it = elements_.rbegin(); it != elements_.rend(); ++it) {
                auto* button = dynamic_cast<UiButton*>(*it);
                if (button && button->containsPoint(point)) {
                    cursorType = CursorType::Hand;
                    break;
                }
            }
        }

        if (cursorType == requestedCursorType_) return;
        requestedCursorType_ = cursorType;
        MessageBus::Get().send(ThreadName::Input, [cursorType]() {
            Runtime::get().inputThread->setCursorTypeOverride(cursorType);
        });
    }

    bool UiWrapper::isDebugModeOn() const {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        return engine_ && engine_->isDebugModeOn();
    }

    void UiWrapper::logSelectedElementPosition() {
        std::lock_guard<std::recursive_mutex> lock(uiMutex_);
        if (engine_) engine_->logSelectedElementPosition();
    }

} // namespace kc::engine
