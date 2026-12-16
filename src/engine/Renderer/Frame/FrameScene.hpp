#pragma once
#include <utility>
#include <vector>
#include <glm/glm.hpp>

namespace kc::engine {

    struct CameraData {
        glm::mat4 viewProj{1.0f};
        glm::vec3 position{0.0f};
    };

    struct TerrainDraw {
        uint64_t chunkKey = 0;
        glm::vec3 worldOrigin{0.0f};
        // CPU mesh counts mirrored from the chunk's SubChunks. Lets the renderer
        // skip empty opaque/transparent passes before buffer binds/push constants.
        uint32_t opaqueIndexCount = 0;
        uint32_t transparentIndexCount = 0;
    };

    struct TerrainPass {
        std::vector<TerrainDraw> draws;
        // Whether the world pass runs this frame. Kept separate from
        // WorldBackground so that a screen which wants the world drawn can never
        // be mistaken for one that does not.
        bool renderTerrain = false;
    };

    // Which clear colour the frame starts from. This used to be inferred from
    // TerrainPass::renderTerrain, which meant the world screen fell back to the
    // menu's dark grey whenever the culling pass happened to produce zero visible
    // chunks -- a full-screen grey flash in the middle of gameplay. Picking the
    // background explicitly removes that coupling.
    enum class WorldBackground {
        // Sky blue, with depth: the world pass.
        Sky,
        // Flat dark grey, no depth: the main menu backdrop.
        MenuDim,
    };

    struct UiPass {
        bool enabled = false;
    };

    struct HighlightPass {
        bool enabled = false;
        glm::vec3 position{0.0f};
    };

    struct FrameStats {
        float delta = 0.0f;

        double cpuTickMs = 0.0;
        double cpuFrameTimeMs = 0.0;
    };

    struct Settings {
        // RendererSettings renderSettings;
    };

    struct FrameScene {
        // Set by the screen that owns a live metrics overlay. The renderer
        // keeps GPU timestamp/pipeline-stat queries enabled only while some
        // consumer needs the values, so this defaults to false (e.g. menu).
        bool profilingQueriesEnabled = false;

        CameraData camera;

    TerrainPass terrain;

    // Defaults to Sky: a screen has to opt in to the dim menu backdrop, so
    // forgetting to set it can never blank out the world.
    WorldBackground background = WorldBackground::Sky;

    UiPass ui;

    HighlightPass highlight;

    Settings settings;

    FrameStats stats;

    // Restores every field to the same state as a freshly default-constructed
    // FrameScene. The draw vector's allocation is moved out and back so the
    // next world frame does not reallocate its chunk list every time a buffer
    // is recycled.
    void reset() {
        auto draws = std::move(terrain.draws);
        draws.clear();
        *this = FrameScene{};
        terrain.draws = std::move(draws);
    }
};

} // namespace kc::engine
