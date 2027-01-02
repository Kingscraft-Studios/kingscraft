#pragma once

#include "engine/Renderer/Frame/FrameContext.hpp"
#include <memory>
#include <vector>
#include <functional>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

class PostProcessEffect {
public:
    virtual ~PostProcessEffect() = default;
    virtual const char* name() const = 0;

    virtual void preScene(VkCommandBuffer cmd, uint32_t frameIndex,
                          const std::function<void(const FrameContext&)>& renderGlow,
                          const FrameContext& ctx) = 0;

    virtual void postScene(VkCommandBuffer cmd, uint32_t frameIndex,
                           const FrameContext& ctx) = 0;
};

class PostProcessing {
public:
    void addEffect(Ptr<PostProcessEffect> effect);

    PostProcessEffect* getEffect(const char* name);

    void preScene(const FrameContext& ctx,
                  const std::function<void(const FrameContext&)>& renderGlow);

    void postScene(const FrameContext& ctx);

private:
    std::vector<Ptr<PostProcessEffect>> effects_;
};

} // namespace kc::engine
