#pragma once

#include <string>
#include <utility>

#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Physics/AABB.hpp"

namespace kc::engine {

class Block {
protected:
    BlockModel model_;
    int textureBaseOffset_ = 0;
    std::string name_;
    mutable AABB collisionBox_{glm::vec3(0.0f), glm::vec3(1.0f)};
    mutable bool collisionBoxReady_ = false;

    // Blocks without a model (air) use this.
    explicit Block(std::string name) : name_(std::move(name)) {}

    virtual AABB setCollisionBox() const = 0;
public:
    // Registers the block's identity and loads its model from the separate
    // model name: resources/models/block/<modelName>.json.
    Block(std::string name, std::string modelName);
    virtual ~Block() = default;

    const BlockModel& getModel() const { return model_; }
    const std::string& getName() const { return name_; }

    // Post-registration mutation only; initialization goes through the ctor.
    void setModel(BlockModel model) { model_ = std::move(model); }
    virtual bool isAir() const { return false; }

    int getTextureBaseOffset() const { return textureBaseOffset_; }
    void setTextureBaseOffset(int offset) { textureBaseOffset_ = offset; }

    const AABB& getCollisionBox() const {
        if (!collisionBoxReady_) {
            collisionBox_ = setCollisionBox();
            collisionBoxReady_ = true;
        }
        return collisionBox_;
    }

    virtual bool isSolid() const { return true; }
    virtual bool isTransparent() const { return false; }
    virtual bool isLiquid() const { return false; }
    virtual bool isReplaceable() const { return false; }
    virtual int getLightEmission() const { return 0; }
    virtual int getLightAbsorption() const { return isTransparent() ? 0 : 15; }
    virtual float getHardness() const { return 1.0f; }
};

} // namespace kc::engine
