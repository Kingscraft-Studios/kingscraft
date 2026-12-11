#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Physics/AABB.hpp"

namespace kc::engine {

class Block {
protected:
    BlockModel model_;
    int textureBaseOffset_ = 0;
    uint64_t encodedId_ = 0;
    mutable AABB collisionBox_{glm::vec3(0.0f), glm::vec3(1.0f)};
    mutable bool collisionBoxReady_ = false;

    // Blocks without a model (air) use this.
    Block() = default;

    virtual AABB setCollisionBox() const = 0;
public:
    // Registers the block's identity and loads its model. The model path is
    // derived from `name`: resources/models/block/<name>.json.
    Block(uint64_t encodedId, std::string name);
    virtual ~Block() = default;

    const BlockModel& getModel() const { return model_; }

    // Post-registration mutation only; initialization goes through the ctor.
    void setModel(BlockModel model) { model_ = std::move(model); }
    void setEncodedId(uint64_t encoded) { encodedId_ = encoded; }

    // Encoded uint64 identifier used as the persisted/cell value. Air overrides
    // this to 0 (the "empty cell" encoding) so heightmaps, collision and the
    // mesher keep treating 0 as "nothing".
    virtual uint64_t getEncodedId() const { return encodedId_; }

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
