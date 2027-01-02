#pragma once

#include "engine/core/image.h"
#include "engine/core/mesh_data.h"
#include "engine/core/result.h"
#include "engine/rendering/camera_view.h"
#include "engine/rendering/clouds.h"
#include "engine/rendering/effect_mesh.h"
#include "engine/rendering/graphics_quality.h"
#include "engine/rendering/night_lights.h"

#include <cstddef>
#include <filesystem>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <memory>
#include <span>
#include <string>

namespace circuit::rendering {

/// References to objects owned by the Renderer. They stay valid until it is destroyed, unless stated.
struct MaterialId {
    std::size_t index;
};
struct ModelId {
    std::size_t index;
};
struct NodeId {
    std::size_t index;
};
struct OverlayId {
    std::size_t index;
};
/// Valid until remove_ground_mesh().
struct GroundMeshId {
    std::size_t number;
};

struct EffectId {
    std::size_t index;
};

struct MaterialTexture {
    std::string parameter; ///< Name of the sampler in the material.
    std::filesystem::path file;
    bool is_color = true; ///< False for data such as normal maps, which must not be decoded from sRGB.
};

/// Draws the world. Metal on macOS, Vulkan on Windows, through Filament, whose types do not appear here.
///
/// Render frame: metres, +X right (east), +Y up, -Z forward (north). Transforms and the camera are double
/// precision; the GPU receives them relative to the camera, so detail holds up far from the frame's origin.
///
/// Main thread only. The native window must outlive the Renderer.
class Renderer {
public:
    struct Target {
        void* native_window = nullptr; ///< From Window::native_surface(). Null draws off screen.
        glm::uvec2 size_px{1280, 720};
        float refresh_rate_hz = 60.0F;
    };

    static core::Result<Renderer> create(const Target& target, GraphicsQuality quality);

    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) = delete;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    ~Renderer();

    /// Lights the scene with the sun at a unit direction, below the horizon too, and the matching clear sky,
    /// and exposes for that light. At night the moon takes the place of the sun if it is up. Takes a second
    /// or two: not for every frame.
    void set_sun(const glm::vec3& to_sun, const Moonlight& moon = {});
    /// Flames that light the ground and the aircraft in the dark, until the next call. By day nobody would
    /// notice, and nothing is done. Those past kMostFlameLights are left out.
    static constexpr std::size_t kMostFlameLights = 4;
    void set_flame_lights(std::span<const FlameLight> lights);
    /// Fills the sky with clouds, which also shade the ground. Needs clouds.filamat and cloud_layer.filamat
    /// in `folder`. Takes about a second at the first call.
    core::Result<void> set_clouds(const CloudLayer& layer, const std::filesystem::path& folder);
    /// The clouds stay where they are over the ground: the place of the render frame's origin in their
    /// pattern, in metres east and south.
    void set_cloud_origin(const glm::dvec2& east_south_m);
    /// Lets only this share of the light through to the camera, above 0 and up to 1, as dark glasses do. What
    /// shines by itself, such as displays and overlays, stays as bright.
    void set_light_transmission(double share);

    core::Result<MaterialId> load_material(const std::filesystem::path& file,
                                           std::span<const MaterialTexture> textures = {});
    /// Shows a picture on everything with this material, which needs a parameter 'picture'. Copies it.
    void set_picture(MaterialId material, const core::Image& picture);
    /// Adds ground and shows it with the mesh's origin and axes those of the render frame. It receives
    /// shadows, and casts them only if asked to. The mesh needs colours if the material reads them.
    core::Result<GroundMeshId> add_ground_mesh(const core::MeshData& mesh, MaterialId material,
                                               bool casts_shadow = false);
    /// What create() was given.
    GraphicsQuality quality() const;
    void set_ground_transform(GroundMeshId mesh, const glm::dmat4& render_from_mesh);
    void set_ground_visible(GroundMeshId mesh, bool visible);
    void remove_ground_mesh(GroundMeshId mesh);

    /// Prepares a place for something that changes from frame to frame and that one sees through, such as
    /// smoke.
    EffectId add_effect(MaterialId material);
    /// Shows it until the next call. Costs a copy of the mesh. An empty mesh shows nothing. Clouds are in
    /// front of it if `behind_clouds`, and behind it otherwise: both have no depth that tells.
    void set_effect(EffectId effect, const EffectMesh& mesh, bool behind_clouds = false);

    /// Loads a self-contained binary glTF file (.glb) and shows it.
    core::Result<ModelId> load_model(const std::filesystem::path& file);
    void set_model_transform(ModelId model, const glm::dmat4& render_from_model);
    void set_model_visible(ModelId model, bool visible);
    /// Shows or leaves out the transparent parts of a model, with the reflections and the tint on them.
    void set_glass_visible(ModelId model, bool visible);
    /// Length on the screen, in pixels, of the longest side of the model's box if it is seen square on, from
    /// where the camera and the model now are. Infinite from inside the box.
    double model_size_px(ModelId model) const;
    /// Finds a node, such as a joint, by its name in the file. Call before moving any of the model's nodes.
    core::Result<NodeId> find_node(ModelId model, const std::string& name);
    /// Moves a node from its resting place by `motion`, given in the model's coordinates. Children follow.
    void set_node_motion(NodeId node, const glm::dmat4& motion);

    /// Prepares a place for a picture over the frame, such as text. Later ones cover earlier ones. The
    /// material is overlay.mat.
    core::Result<OverlayId> add_overlay(MaterialId material);
    /// Shows a picture, its colours unchanged, one pixel of it on each pixel of the window. Copies it.
    void set_overlay(OverlayId overlay, const core::Image& picture, glm::ivec2 left_top_px);
    void hide_overlay(OverlayId overlay);

    void set_camera(const CameraView& view);
    void resize(glm::uvec2 size_px);

    /// Draws one frame. Returns false if the GPU is still busy with earlier frames and this one was skipped.
    bool draw();
    /// Draws one frame, waits for it and returns it.
    core::Result<core::Image> draw_and_capture();

private:
    struct Impl;
    explicit Renderer(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace circuit::rendering
