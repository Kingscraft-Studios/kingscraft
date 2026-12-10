#pragma once

#include <utility>

#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Physics/AABB.hpp"
#include "engine/Core/Registry.hpp"

namespace kc::engine {

class Block {
protected:
    BlockModel model_;
    int textureBaseOffset_ = 0;
    uint64_t encodedId_ = 0;
    mutable AABB collisionBox_{glm::vec3(0.0f), glm::vec3(1.0f)};
    mutable bool collisionBoxReady_ = false;

    virtual AABB setCollisionBox() const = 0;
public:
    Block() = default;
    explicit Block(BlockModel model) : model_(std::move(model)) {}
    virtual ~Block() = default;

    const BlockModel& getModel() const { return model_; }

    // Payload fill: the object exists from the synchronous identity pass, and
    // this runs on the registry build thread before built_ becomes true. No
    // reader may touch the model before that barrier.
    void setModel(BlockModel model) { model_ = std::move(model); }

    // Assigned by the registry during the synchronous identity pass. Gameplay
    // carries a `const Block*` and reads the cell encoding through this field,
    // so it never has to hold a RegistryKey or do a reverse registry scan.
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
