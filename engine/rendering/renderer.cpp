#include "engine/rendering/renderer.h"

#include "engine/core/file.h"
#include "engine/core/log.h"
#include "engine/rendering/filament_ptr.h"
#include "engine/rendering/sky.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filament-iblprefilter/IBLPrefilterContext.h>
#include <filament/Camera.h>
#include <filament/ColorGrading.h>
#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Options.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/SwapChain.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/ToneMapper.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <format>
#include <geometry/SurfaceOrientation.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <gltfio/Animator.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>
#include <limits>
#include <map>
#include <math/half.h>
#include <math/mat4.h>
#include <numbers>
#include <optional>
#include <thread>
#include <utility>
#include <utils/NameComponentManager.h>
#include <vector>

namespace circuit::rendering {
namespace {

namespace fm = filament::math;
namespace gltfio = filament::gltfio;
using filament::Engine;
using filament::Texture;

/// Image-based light values are stored divided by this, which keeps them well inside half-float range.
constexpr float kDaySkyIntensity = 30'000.0F;
constexpr float kAperture = 16.0F;
constexpr float kShutterS = 1.0F / 125.0F;
constexpr float kLongestShutterS = 60.0F; ///< Filament accepts no more.
constexpr float kDaySensitivity = 160.0F;
constexpr std::uint32_t kSkyFaceSize = 128;
constexpr std::uint32_t kHazeFaceSize = 32;
constexpr float kHorizonMargin = 2.0F * 2.0F / static_cast<float>(kSkyFaceSize); ///< About two texels.

fm::mat4 to_filament(const glm::dmat4& matrix) {
    return std::bit_cast<fm::mat4>(matrix);
}
glm::dmat4 to_glm(const fm::mat4& matrix) {
    return std::bit_cast<glm::dmat4>(matrix);
}

/// Moves `data` into a Filament buffer descriptor that frees it once the GPU has a copy.
template <typename Descriptor, typename T, typename... Args>
Descriptor buffer_from(std::vector<T> data, Args... args) {
    auto owned = std::make_unique<std::vector<T>>(std::move(data));
    void* bytes = owned->data();
    const std::size_t size = owned->size() * sizeof(T);
    return Descriptor(
        bytes, size, args...,
        [](void*, std::size_t, void* user) { delete static_cast<std::vector<T>*>(user); }, owned.release());
}

struct EngineDeleter {
    void operator()(Engine* engine) const { Engine::destroy(engine); }
};
struct AssetLoaderDeleter {
    void operator()(gltfio::AssetLoader* loader) const { gltfio::AssetLoader::destroy(&loader); }
};
struct AssetDeleter {
    gltfio::AssetLoader* loader = nullptr;
    void operator()(gltfio::FilamentAsset* asset) const { loader->destroyAsset(asset); }
};
struct MaterialProviderDeleter {
    void operator()(gltfio::MaterialProvider* provider) const {
        provider->destroyMaterials(); // Not done by the provider's own destructor.
        delete provider;
    }
};

/// A picture that changes, for a material's parameter 'picture'.
struct Picture {
    FilamentPtr<Texture> texture;
    glm::uvec2 size_px{0};

    void show(Engine& engine, filament::MaterialInstance& instance, const core::Image& image, bool in_scene) {
        const glm::uvec2 size(image.width, image.height);
        if (size != size_px) {
            // Pictures in the scene are seen from any distance and need smaller copies; those on the screen
            // do not.
            Texture::Builder builder;
            builder.width(size.x).height(size.y).format(Texture::InternalFormat::RGBA8);
            if (in_scene) {
                builder.levels(static_cast<std::uint8_t>(std::bit_width(std::max(size.x, size.y))));
                builder.usage(Texture::Usage::DEFAULT | Texture::Usage::BLIT_SRC | Texture::Usage::BLIT_DST |
                              Texture::Usage::GEN_MIPMAPPABLE);
            }
            FilamentPtr<Texture> larger = own(engine, builder.build(engine));
            filament::TextureSampler sampler(filament::TextureSampler::MinFilter::NEAREST,
                                             filament::TextureSampler::MagFilter::NEAREST);
            if (in_scene) {
                sampler = filament::TextureSampler(filament::TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR,
                                                   filament::TextureSampler::MagFilter::LINEAR);
                sampler.setAnisotropy(4.0F);
            }
            instance.setParameter("picture", larger.get(), sampler);
            texture = std::move(larger); // Only now is the previous one unused.
            size_px = size;
        }
        texture->setImage(engine, 0,
                          buffer_from<Texture::PixelBufferDescriptor>(image.rgba, Texture::Format::RGBA,
                                                                      Texture::Type::UBYTE));
        if (in_scene) {
            texture->generateMipmaps(engine);
        }
    }
};

struct LoadedMaterial {
    FilamentPtr<filament::Material> material;
    std::vector<FilamentPtr<Texture>> textures;
    Picture picture;
    FilamentPtr<filament::MaterialInstance> instance; ///< Destroyed first.
};

struct GroundMesh {
    FilamentPtr<filament::VertexBuffer> vertices;
    FilamentPtr<filament::IndexBuffer> indices;
    ScopedEntity entity; ///< Destroyed first.
    bool visible = true;
};

struct Overlay {
    Picture picture;
    FilamentPtr<filament::MaterialInstance> instance;
    ScopedEntity entity; ///< Destroyed first.
};

struct ModelNode {
    std::string name;
    std::size_t model;
    utils::Entity entity;
    glm::dmat4 model_from_rest{1.0};   ///< Resting transform from the model's root.
    glm::dmat4 parent_from_model{1.0}; ///< Inverse of the parent's resting transform.
};

/// Direction through the centre of a texel, for the usual cube map layout (+X, -X, +Y, -Y, +Z, -Z).
glm::vec3 cube_direction(std::uint32_t face, std::uint32_t column, std::uint32_t row,
                         std::uint32_t face_size) {
    const float x = (static_cast<float>(column) + 0.5F) * 2.0F / static_cast<float>(face_size) - 1.0F;
    const float y = 1.0F - (static_cast<float>(row) + 0.5F) * 2.0F / static_cast<float>(face_size);
    switch (face) {
    case 0:
        return glm::normalize(glm::vec3(1.0F, y, -x));
    case 1:
        return glm::normalize(glm::vec3(-1.0F, y, x));
    case 2:
        return glm::normalize(glm::vec3(x, 1.0F, -y));
    case 3:
        return glm::normalize(glm::vec3(x, -1.0F, y));
    case 4:
        return glm::normalize(glm::vec3(x, y, 1.0F));
    default:
        return glm::normalize(glm::vec3(-x, y, -1.0F));
    }
}

/// Whether what is behind it shows through.
bool is_glass(const filament::MaterialInstance& material) {
    const filament::BlendingMode mode = material.getMaterial()->getBlendingMode();
    return mode != filament::BlendingMode::OPAQUE && mode != filament::BlendingMode::MASKED;
}

} // namespace

// Members are destroyed bottom to top, so each one may use anything declared above it.
struct Renderer::Impl {
    Impl(Engine* created, GraphicsQuality chosen_quality)
        : engine(created), quality(chosen_quality), camera_entity(*created), sun_entity(*created),
          overlay_camera_entity(*created) {}

    std::unique_ptr<Engine, EngineDeleter> engine;
    GraphicsQuality quality;
    bool headless = false;
    glm::uvec2 size_px{0};
    double vertical_fov_rad = 0.8;
    double near_m = CameraView{}.near_m;

    FilamentPtr<filament::SwapChain> swap_chain;
    FilamentPtr<filament::Renderer> renderer;
    ScopedEntity camera_entity;
    ScopedEntity sun_entity;
    filament::Camera* camera = nullptr; ///< A component of camera_entity.
    FilamentPtr<filament::ColorGrading> color_grading;

    FilamentPtr<Texture> sky_texture;
    FilamentPtr<Texture> reflections;
    FilamentPtr<Texture> irradiance;
    float shutter_s = kShutterS; ///< With sensitivity, the exposure for the light of the sky.
    float sensitivity = kDaySensitivity;
    float light_transmission = 1.0F;
    std::optional<glm::vec3> to_sun; ///< What the sky was computed for.
    FilamentPtr<Texture> haze;
    FilamentPtr<filament::Skybox> skybox;
    FilamentPtr<filament::IndirectLight> indirect_light;
    FilamentPtr<filament::Scene> scene;
    FilamentPtr<filament::View> view;

    std::unique_ptr<gltfio::TextureProvider> image_decoder;
    FilamentPtr<Texture>
        placeholder_texture; ///< One texel, for samplers that shaders declare but do not read.
    std::vector<LoadedMaterial> materials;
    std::map<std::size_t, GroundMesh> ground_meshes;
    std::size_t next_ground_mesh = 0;

    ScopedEntity overlay_camera_entity;
    filament::Camera* overlay_camera = nullptr;           ///< In pixels from the top left.
    FilamentPtr<filament::VertexBuffer> overlay_vertices; ///< A unit square.
    FilamentPtr<filament::IndexBuffer> overlay_indices;
    FilamentPtr<filament::Scene> overlay_scene;
    FilamentPtr<filament::View> overlay_view;
    std::vector<Overlay> overlays;

    std::unique_ptr<gltfio::MaterialProvider, MaterialProviderDeleter> model_materials;
    std::unique_ptr<utils::NameComponentManager> names;
    std::unique_ptr<gltfio::AssetLoader, AssetLoaderDeleter> asset_loader;
    std::vector<std::unique_ptr<gltfio::FilamentAsset, AssetDeleter>> models;
    std::vector<ModelNode> nodes;

    void configure_view(float refresh_rate_hz);
    void create_overlay_view();
    void update_projection();
    /// Whether the model is in the scene.
    bool shows(const gltfio::FilamentAsset& model) const;
    /// Brings the skins of the models that are shown to where their joints are.
    void update_bones();
    void render_views();
    void expose() { camera->setExposure(kAperture, shutter_s * light_transmission, sensitivity); }
    bool begin_frame() { return renderer->beginFrame(swap_chain.get()); }
};

Renderer::Renderer(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Renderer::Renderer(Renderer&&) noexcept = default;
Renderer::~Renderer() = default;

core::Result<Renderer> Renderer::create(const Target& target, GraphicsQuality quality) {
#if defined(__APPLE__)
    constexpr auto kBackend = Engine::Backend::METAL;
    constexpr const char* kRequirement = "Circuit needs a graphics processor with Metal support";
#else
    constexpr auto kBackend = Engine::Backend::VULKAN;
    constexpr const char* kRequirement =
        "Circuit needs a graphics processor and driver with Vulkan 1.1 support";
#endif
    Engine::Config config;
    config.driverHandleArenaSizeMB = 32; // Each of up to 1,500 terrain tiles has several buffers.
    Engine* engine = Engine::Builder().backend(kBackend).config(&config).build();
    if (engine == nullptr) {
        return core::Error{std::format("Could not start the graphics device. {}.", kRequirement)};
    }
    auto impl = std::make_unique<Impl>(engine, quality);
    impl->headless = target.native_window == nullptr;
    impl->size_px = glm::max(target.size_px, glm::uvec2(1));

    // Readable so screenshots can be taken from the real output.
    constexpr auto kFlags = filament::SwapChain::CONFIG_READABLE;
    impl->swap_chain =
        own(*engine, impl->headless ? engine->createSwapChain(impl->size_px.x, impl->size_px.y, kFlags)
                                    : engine->createSwapChain(target.native_window, kFlags));
    impl->renderer = own(*engine, engine->createRenderer());
    impl->scene = own(*engine, engine->createScene());
    impl->view = own(*engine, engine->createView());
    impl->camera = engine->createCamera(impl->camera_entity.get());
    if (!impl->swap_chain || !impl->renderer || !impl->scene || !impl->view || impl->camera == nullptr) {
        return core::Error{"Could not create the graphics output for the window."};
    }

    // Full double-precision translations: far from the origin, positions stay exact relative to the camera.
    engine->getTransformManager().setAccurateTranslationsEnabled(true);

    impl->configure_view(target.refresh_rate_hz);
    impl->create_overlay_view();
    impl->placeholder_texture = own(
        *engine, Texture::Builder().width(1).height(1).format(Texture::InternalFormat::RGBA8).build(*engine));
    impl->placeholder_texture->setImage(
        *engine, 0,
        buffer_from<Texture::PixelBufferDescriptor>(std::vector<std::uint8_t>{255, 255, 255, 255},
                                                    Texture::Format::RGBA, Texture::Type::UBYTE));
    impl->image_decoder.reset(gltfio::createStbProvider(engine));
    impl->model_materials.reset(
        gltfio::createUbershaderProvider(engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE));
    impl->names = std::make_unique<utils::NameComponentManager>(utils::EntityManager::get());
    impl->asset_loader.reset(
        gltfio::AssetLoader::create({engine, impl->model_materials.get(), impl->names.get()}));
    return Renderer(std::move(impl));
}

void Renderer::Impl::configure_view(float refresh_rate_hz) {
    view->setScene(scene.get());
    view->setCamera(camera);
    view->setName("main");
    // The "sunny 16" rule, two thirds of a stop brighter so an 18% grey card in this sun displays as mid
    // grey.
    camera->setExposure(kAperture, kShutterS, kDaySensitivity);

    const filament::ACESLegacyToneMapper tone_mapper;
    color_grading = own(*engine, filament::ColorGrading::Builder().toneMapper(&tone_mapper).build(*engine));
    view->setColorGrading(color_grading.get());

    const bool low = quality == GraphicsQuality::kLow;
    const bool high = quality == GraphicsQuality::kHigh;

    view->setAntiAliasing(filament::AntiAliasing::FXAA);
    filament::MultiSampleAntiAliasingOptions multisampling;
    multisampling.enabled = !low;
    view->setMultiSampleAntiAliasingOptions(multisampling);
    // The variance types (VSM, PCSS and the deprecated DPCF) lose the shadows on surfaces that cast none
    // themselves, such as the ground.
    view->setShadowType(filament::ShadowType::PCF);

    filament::AmbientOcclusionOptions occlusion;
    occlusion.enabled = !low;
    occlusion.radius = 0.6F;
    occlusion.quality = high ? filament::QualityLevel::HIGH : filament::QualityLevel::LOW;
    occlusion.upsampling = high ? filament::QualityLevel::HIGH : filament::QualityLevel::LOW;
    view->setAmbientOcclusionOptions(occlusion);

    filament::BloomOptions bloom;
    bloom.enabled = high;
    bloom.strength = 0.05F;
    view->setBloomOptions(bloom);
    view->setScreenSpaceRefractionEnabled(!low);
    if (headless) {
        view->setDithering(
            filament::Dithering::NONE); // Random per frame; off screen, equal scenes give equal images.
    }

    filament::DynamicResolutionOptions scaling;
    scaling.enabled = !high && !headless; // Off screen, images must not depend on how fast the GPU is.
    scaling.homogeneousScaling = true;
    const float smallest = low ? 0.5F : 0.7F;
    scaling.minScale = {smallest, smallest};
    view->setDynamicResolutionOptions(scaling);

    filament::Renderer::DisplayInfo display;
    display.refreshRate = refresh_rate_hz;
    renderer->setDisplayInfo(display);

    view->setViewport({0, 0, size_px.x, size_px.y});
    update_projection();
}

void Renderer::Impl::create_overlay_view() {
    const std::vector<glm::vec2> corners{{0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}};
    overlay_vertices = own(
        *engine,
        filament::VertexBuffer::Builder()
            .vertexCount(4)
            .bufferCount(1)
            .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT2)
            .attribute(filament::VertexAttribute::UV0, 0, filament::VertexBuffer::AttributeType::FLOAT2)
            .build(*engine));
    overlay_vertices->setBufferAt(*engine, 0, buffer_from<filament::VertexBuffer::BufferDescriptor>(corners));
    overlay_indices = own(*engine, filament::IndexBuffer::Builder()
                                       .indexCount(6)
                                       .bufferType(filament::IndexBuffer::IndexType::USHORT)
                                       .build(*engine));
    overlay_indices->setBuffer(*engine, buffer_from<filament::IndexBuffer::BufferDescriptor>(
                                            std::vector<std::uint16_t>{0, 1, 2, 2, 1, 3}));
    overlay_scene = own(*engine, engine->createScene());
    overlay_view = own(*engine, engine->createView());
    overlay_camera = engine->createCamera(overlay_camera_entity.get());
    overlay_view->setName("overlay");
    overlay_view->setScene(overlay_scene.get());
    overlay_view->setCamera(overlay_camera);
    // Nothing may touch the colours, and the frame below must show through.
    overlay_view->setPostProcessingEnabled(false);
    overlay_view->setBlendMode(filament::BlendMode::TRANSLUCENT);
    overlay_view->setShadowingEnabled(false);
    overlay_view->setViewport({0, 0, size_px.x, size_px.y});
    update_projection();
}

bool Renderer::Impl::shows(const gltfio::FilamentAsset& model) const {
    return scene->hasEntity(model.getRenderableEntities()[0]); // load_model() refuses a model without any.
}

void Renderer::Impl::update_bones() {
    for (const auto& model : models) {
        if (shows(*model)) {
            model->getInstance()->getAnimator()->updateBoneMatrices();
        }
    }
}

void Renderer::Impl::render_views() {
    renderer->render(view.get());
    if (overlay_scene->getRenderableCount() > 0) {
        renderer->render(overlay_view.get());
    }
}

void Renderer::Impl::update_projection() {
    CameraView view;
    view.near_m = near_m;
    const double aspect = static_cast<double>(size_px.x) / static_cast<double>(size_px.y);
    camera->setProjection(glm::degrees(vertical_fov_rad), aspect, near_m, view.far_m());
    if (overlay_camera != nullptr) {
        overlay_camera->setProjection(filament::Camera::Projection::ORTHO, 0.0, size_px.x, size_px.y, 0.0,
                                      0.0, 1.0);
    }
}

void Renderer::set_sun(const glm::vec3& to_sun) {
    Impl& r = *impl_;
    if (r.to_sun == to_sun) {
        return; // The sky takes a second or more to compute.
    }
    r.to_sun = to_sun;
    Engine& engine = *r.engine;
    const SkyModel sky(to_sun);
    const float gain = exposure_gain(sky.ground_illuminance().y);
    // Filament limits the sensitivity to 204,800 without a word, far below what a night needs. A longer
    // shutter brightens just as much, up to 60 s, and nothing here blurs with it.
    const float shutter_gain = std::min(gain, kLongestShutterS / kShutterS);
    r.shutter_s = kShutterS * shutter_gain;
    r.sensitivity = kDaySensitivity * gain / shutter_gain;
    r.expose();
    // Follows the exposure, so the texture's half floats hold numbers of the same size by day and by night.
    const float sky_intensity = kDaySkyIntensity / gain;

    std::vector<fm::half4> texels;
    texels.reserve(std::size_t{6} * kSkyFaceSize * kSkyFaceSize);
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t row = 0; row < kSkyFaceSize; ++row) {
            for (std::uint32_t column = 0; column < kSkyFaceSize; ++column) {
                glm::vec3 direction = cube_direction(face, column, row, kSkyFaceSize);
                if (direction.y < 0.0F && direction.y > -kHorizonMargin) {
                    // Continue the sky just past the horizon, or filtering would mix ground into its edge.
                    direction = glm::normalize(glm::vec3(direction.x, 0.0F, direction.z));
                }
                const glm::vec3 value = sky.luminance(direction) / sky_intensity;
                texels.emplace_back(fm::half(value.x), fm::half(value.y), fm::half(value.z), fm::half(1.0F));
            }
        }
    }

    r.scene->setSkybox(nullptr);
    r.scene->setIndirectLight(nullptr);
    r.skybox.reset(); // Before the textures they use.
    r.indirect_light.reset();
    r.sky_texture = own(engine, Texture::Builder()
                                    .width(kSkyFaceSize)
                                    .height(kSkyFaceSize)
                                    .levels(static_cast<std::uint8_t>(std::bit_width(kSkyFaceSize)))
                                    .sampler(Texture::Sampler::SAMPLER_CUBEMAP)
                                    .format(Texture::InternalFormat::RGBA16F)
                                    .usage(Texture::Usage::DEFAULT | Texture::Usage::GEN_MIPMAPPABLE)
                                    .build(engine));
    r.sky_texture->setImage(engine, 0, 0, 0, 0, kSkyFaceSize, kSkyFaceSize, 6,
                            buffer_from<Texture::PixelBufferDescriptor>(
                                std::move(texels), Texture::Format::RGBA, Texture::Type::HALF));
    {
        IBLPrefilterContext context(engine);
        IBLPrefilterContext::SpecularFilter specular(context);
        IBLPrefilterContext::IrradianceFilter diffuse(context);
        r.reflections = own(engine, specular(r.sky_texture.get()));
        r.irradiance = own(engine, diffuse(r.sky_texture.get()));
    }
    r.indirect_light = own(engine, filament::IndirectLight::Builder()
                                       .reflections(r.reflections.get())
                                       .irradiance(r.irradiance.get())
                                       .intensity(sky_intensity)
                                       .build(engine));
    r.skybox = own(engine, filament::Skybox::Builder()
                               .environment(r.sky_texture.get())
                               .intensity(sky_intensity)
                               .showSun(true)
                               .build(engine));
    r.scene->setIndirectLight(r.indirect_light.get());
    r.scene->setSkybox(r.skybox.get());

    // Haze takes the colour of the sky just above the horizon in the same direction, so distant ground fades
    // into it. One colour for all directions would glow against the dark side of the sky at dusk.
    std::vector<fm::half4> haze_texels;
    haze_texels.reserve(std::size_t{6} * kHazeFaceSize * kHazeFaceSize);
    constexpr float kHazeElevation = 0.02F;
    const glm::vec3 overhead = sky.luminance(glm::vec3(0.0F, 1.0F, 0.0F)) / sky_intensity;
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t row = 0; row < kHazeFaceSize; ++row) {
            for (std::uint32_t column = 0; column < kHazeFaceSize; ++column) {
                const glm::vec3 direction = cube_direction(face, column, row, kHazeFaceSize);
                const glm::vec3 level = glm::normalize(glm::vec3(direction.x, 0.0F, direction.z));
                const glm::vec3 horizon =
                    sky.luminance(glm::normalize(level + glm::vec3(0.0F, kHazeElevation, 0.0F))) /
                    sky_intensity;
                // Straight down every heading meets, so the colour must not depend on it there.
                const float steepness = direction.y * direction.y;
                const glm::vec3 value = glm::mix(horizon, overhead, steepness * steepness);
                haze_texels.emplace_back(fm::half(value.x), fm::half(value.y), fm::half(value.z),
                                         fm::half(1.0F));
            }
        }
    }
    FilamentPtr<Texture> haze = own(engine, Texture::Builder()
                                                .width(kHazeFaceSize)
                                                .height(kHazeFaceSize)
                                                .sampler(Texture::Sampler::SAMPLER_CUBEMAP)
                                                .format(Texture::InternalFormat::RGBA16F)
                                                .build(engine));
    haze->setImage(engine, 0, 0, 0, 0, kHazeFaceSize, kHazeFaceSize, 6,
                   buffer_from<Texture::PixelBufferDescriptor>(std::move(haze_texels), Texture::Format::RGBA,
                                                               Texture::Type::HALF));
    filament::FogOptions fog;
    fog.enabled = true;
    fog.density = 5e-5F; // A clear day: about 95% opaque at 60 km near the ground.
    fog.heightFalloff = 1.0F / 1200.0F;
    fog.skyColor = haze.get();
    fog.cutOffDistance = 5e6F; // Excludes the sky, which already contains its own haze.
    r.view->setFogOptions(fog);
    r.haze = std::move(haze); // Only now is the previous one unused.

    const glm::vec3 illuminance = sky.sun_illuminance();
    // Zero after sunset. The light stays in the scene, dark, and then needs some colour.
    const float brightest = std::max({illuminance.x, illuminance.y, illuminance.z});
    const glm::vec3 color = brightest > 0.0F ? illuminance / brightest : glm::vec3(1.0F);

    const bool low = r.quality == GraphicsQuality::kLow;
    const bool high = r.quality == GraphicsQuality::kHigh;
    filament::LightManager::ShadowOptions shadows;
    shadows.mapSize = low ? 1024 : high ? 4096 : 2048;
    shadows.shadowCascades = low ? 2 : 4;
    shadows.shadowFar = low ? 150.0F : 500.0F;
    // "stable" would stop edges crawling as the camera moves, but Filament 1.82 then spreads every cascade
    // over a sphere of radius shadowFar, which leaves the aircraft with a blur for a shadow.
    shadows.stable = false;
    // With the usual 1, sides that the sun grazes show stripes.
    shadows.normalBias = 3.0F;
    filament::LightManager::ShadowCascades::computePracticalSplits(
        shadows.cascadeSplitPositions, shadows.shadowCascades, 1.0F, shadows.shadowFar, 0.85F);

    r.scene->remove(r.sun_entity.get());
    filament::LightManager::Builder(filament::LightManager::Type::SUN)
        .color({color.x, color.y, color.z})
        .intensity(brightest)
        .direction({-to_sun.x, -to_sun.y, -to_sun.z})
        .castShadows(brightest > 0.0F)
        .shadowOptions(shadows)
        .build(engine, r.sun_entity.get());
    r.scene->addEntity(r.sun_entity.get());
}

void Renderer::set_light_transmission(double share) {
    if (impl_->light_transmission != static_cast<float>(share)) {
        impl_->light_transmission = static_cast<float>(share);
        impl_->expose();
    }
}

core::Result<MaterialId> Renderer::load_material(const std::filesystem::path& file,
                                                 std::span<const MaterialTexture> textures) {
    Impl& r = *impl_;
    Engine& engine = *r.engine;
    const auto package = core::read_file(file);
    if (!package) {
        return package.error();
    }
    LoadedMaterial loaded;
    loaded.material = own(
        engine,
        filament::Material::Builder().package(package.value().data(), package.value().size()).build(engine));
    if (!loaded.material) {
        return core::Error{
            std::format("{} is not a material for this version and platform", core::to_utf8(file))};
    }
    loaded.instance = own(engine, loaded.material->createInstance());
    if (loaded.material->hasParameter("detail")) { // Fine grain, which costs time at each pixel.
        loaded.instance->setParameter("detail", r.quality == GraphicsQuality::kLow ? 0.0F : 1.0F);
    }

    filament::TextureSampler sampler(filament::TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR,
                                     filament::TextureSampler::MagFilter::LINEAR,
                                     filament::TextureSampler::WrapMode::REPEAT);
    sampler.setAnisotropy(8.0F);
    for (const MaterialTexture& source : textures) {
        if (!loaded.material->hasParameter(source.parameter.c_str())) {
            return core::Error{
                std::format("{} has no parameter '{}'", core::to_utf8(file), source.parameter)};
        }
        const auto encoded = core::read_file(source.file);
        if (!encoded) {
            return encoded.error();
        }
        using Flags = gltfio::TextureProvider::TextureFlags;
        gltfio::TextureProvider& decoder = *r.image_decoder;
        const bool accepted =
            decoder.pushTexture(encoded.value().data(), encoded.value().size(), "image/jpeg",
                                source.is_color ? Flags::sRGB : Flags::NONE) != nullptr;
        if (accepted) {
            decoder.waitForCompletion();
            decoder.updateQueue();
        }
        FilamentPtr<Texture> texture = own(engine, accepted ? decoder.popTexture() : nullptr);
        if (!texture) {
            const char* reason = accepted ? decoder.getPopMessage() : decoder.getPushMessage();
            return core::Error{std::format("Could not decode {}: {}", core::to_utf8(source.file),
                                           reason != nullptr ? reason : "unknown image error")};
        }
        loaded.instance->setParameter(source.parameter.c_str(), texture.get(), sampler);
        loaded.textures.push_back(std::move(texture));
    }
    r.materials.push_back(std::move(loaded));
    return MaterialId{r.materials.size() - 1};
}

void Renderer::set_picture(MaterialId material, const core::Image& picture) {
    LoadedMaterial& target = impl_->materials.at(material.index);
    target.picture.show(*impl_->engine, *target.instance, picture, true);
}

core::Result<GroundMeshId> Renderer::add_ground_mesh(const core::MeshData& mesh, MaterialId material,
                                                     bool casts_shadow) {
    Impl& r = *impl_;
    Engine& engine = *r.engine;
    const std::size_t count = mesh.positions.size();
    if (count == 0 || mesh.normals.size() != count || mesh.uvs.size() != count || mesh.indices.empty() ||
        mesh.indices.size() % 3 != 0 || (!mesh.colors.empty() && mesh.colors.size() != count)) {
        return core::Error{"A mesh is empty or its arrays disagree in length."};
    }

    static_assert(sizeof(glm::vec3) == sizeof(fm::float3) && sizeof(glm::vec2) == sizeof(fm::float2));
    const std::unique_ptr<filament::geometry::SurfaceOrientation> orientation(
        filament::geometry::SurfaceOrientation::Builder()
            .vertexCount(count)
            .positions(reinterpret_cast<const fm::float3*>(mesh.positions.data()))
            .normals(reinterpret_cast<const fm::float3*>(mesh.normals.data()))
            .uvs(reinterpret_cast<const fm::float2*>(mesh.uvs.data()))
            .triangleCount(mesh.indices.size() / 3)
            .triangles(reinterpret_cast<const fm::uint3*>(mesh.indices.data()))
            .build());
    if (!orientation) {
        return core::Error{"Could not compute the surface orientation of a mesh."};
    }
    std::vector<fm::short4> tangents(count);
    orientation->getQuats(tangents.data(), count);

    using filament::IndexBuffer;
    using filament::VertexBuffer;
    static_assert(sizeof(glm::u8vec4) == 4);
    const bool colored = !mesh.colors.empty();
    VertexBuffer::Builder vertices;
    vertices.vertexCount(static_cast<std::uint32_t>(count))
        .bufferCount(colored ? 4 : 3)
        .attribute(filament::VertexAttribute::POSITION, 0, VertexBuffer::AttributeType::FLOAT3)
        .attribute(filament::VertexAttribute::TANGENTS, 1, VertexBuffer::AttributeType::SHORT4)
        .normalized(filament::VertexAttribute::TANGENTS)
        .attribute(filament::VertexAttribute::UV0, 2, VertexBuffer::AttributeType::FLOAT2);
    if (colored) {
        vertices.attribute(filament::VertexAttribute::COLOR, 3, VertexBuffer::AttributeType::UBYTE4)
            .normalized(filament::VertexAttribute::COLOR);
    }
    GroundMesh result{own(engine, vertices.build(engine)),
                      own(engine, IndexBuffer::Builder()
                                      .indexCount(static_cast<std::uint32_t>(mesh.indices.size()))
                                      .bufferType(IndexBuffer::IndexType::UINT)
                                      .build(engine)),
                      ScopedEntity(engine)};
    if (colored) {
        result.vertices->setBufferAt(engine, 3, buffer_from<VertexBuffer::BufferDescriptor>(mesh.colors));
    }
    result.vertices->setBufferAt(engine, 0, buffer_from<VertexBuffer::BufferDescriptor>(mesh.positions));
    result.vertices->setBufferAt(engine, 1, buffer_from<VertexBuffer::BufferDescriptor>(std::move(tangents)));
    result.vertices->setBufferAt(engine, 2, buffer_from<VertexBuffer::BufferDescriptor>(mesh.uvs));
    result.indices->setBuffer(engine, buffer_from<IndexBuffer::BufferDescriptor>(mesh.indices));

    glm::vec3 low = mesh.positions.front();
    glm::vec3 high = low;
    for (const glm::vec3& position : mesh.positions) {
        low = glm::min(low, position);
        high = glm::max(high, position);
    }
    const glm::vec3 center = (low + high) / 2.0F;
    const glm::vec3 half_extent = glm::max((high - low) / 2.0F, glm::vec3(0.01F));
    filament::RenderableManager::Builder(1)
        .boundingBox({{center.x, center.y, center.z}, {half_extent.x, half_extent.y, half_extent.z}})
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, result.vertices.get(),
                  result.indices.get())
        .material(0, r.materials.at(material.index).instance.get())
        .castShadows(casts_shadow)
        .receiveShadows(true)
        .build(engine, result.entity.get());
    engine.getTransformManager().create(result.entity.get());
    r.scene->addEntity(result.entity.get());
    const GroundMeshId id{r.next_ground_mesh++};
    r.ground_meshes.emplace(id.number, std::move(result));
    return id;
}

void Renderer::set_ground_transform(GroundMeshId mesh, const glm::dmat4& render_from_mesh) {
    filament::TransformManager& transforms = impl_->engine->getTransformManager();
    transforms.setTransform(transforms.getInstance(impl_->ground_meshes.at(mesh.number).entity.get()),
                            to_filament(render_from_mesh));
}

void Renderer::set_ground_visible(GroundMeshId mesh, bool visible) {
    GroundMesh& target = impl_->ground_meshes.at(mesh.number);
    if (target.visible == visible) {
        return;
    }
    target.visible = visible;
    if (visible) {
        impl_->scene->addEntity(target.entity.get());
    } else {
        impl_->scene->remove(target.entity.get());
    }
}

void Renderer::remove_ground_mesh(GroundMeshId mesh) {
    impl_->scene->remove(impl_->ground_meshes.at(mesh.number).entity.get());
    impl_->ground_meshes.erase(mesh.number);
}

core::Result<ModelId> Renderer::load_model(const std::filesystem::path& file) {
    Impl& r = *impl_;
    const auto bytes = core::read_file(file);
    if (!bytes) {
        return bytes.error();
    }
    std::unique_ptr<gltfio::FilamentAsset, AssetDeleter> asset(
        r.asset_loader->createAsset(bytes.value().data(), static_cast<std::uint32_t>(bytes.value().size())),
        AssetDeleter{r.asset_loader.get()});
    if (!asset) {
        return core::Error{std::format("{} is not a readable glTF model", core::to_utf8(file))};
    }
    if (asset->getResourceUriCount() != 0) {
        return core::Error{
            std::format("{} refers to other files; export it as a self-contained .glb", core::to_utf8(file))};
    }
    if (asset->getRenderableEntityCount() == 0) {
        return core::Error{std::format("{} contains nothing to draw", core::to_utf8(file))};
    }
    gltfio::ResourceConfiguration configuration{};
    configuration.engine = r.engine.get();
    configuration.normalizeSkinningWeights = true;
    gltfio::ResourceLoader resources(configuration);
    resources.addTextureProvider("image/png", r.image_decoder.get());
    resources.addTextureProvider("image/jpeg", r.image_decoder.get());
    if (!resources.loadResources(asset.get())) {
        return core::Error{
            std::format("The geometry or textures in {} could not be loaded", core::to_utf8(file))};
    }
    // Filament's stock material leaves absent clear-coat textures unbound and then warns about each one.
    filament::MaterialInstance* const* instances = asset->getInstance()->getMaterialInstances();
    for (std::size_t i = 0; i < asset->getInstance()->getMaterialInstanceCount(); ++i) {
        // Glass would cast the shadow of a solid thing, and leave the cockpit in the dark at noon.
        if (is_glass(*instances[i])) {
            using Culling = filament::MaterialInstance::CullingMode;
            instances[i]->setCullingMode(instances[i]->getCullingMode(), Culling::FRONT_AND_BACK);
        }
        for (const auto& [map, uv_index] : {std::pair{"clearCoatMap", "clearCoatIndex"},
                                            std::pair{"clearCoatRoughnessMap", "clearCoatRoughnessIndex"},
                                            std::pair{"clearCoatNormalMap", "clearCoatNormalIndex"}}) {
            const filament::Material* material = instances[i]->getMaterial();
            if (material->hasParameter(map) && instances[i]->getParameter<int>(uv_index) < 0) {
                instances[i]->setParameter(map, r.placeholder_texture.get(), filament::TextureSampler());
            }
        }
    }
    asset->getInstance()->getAnimator(); // Creates the skinning state while the source data is available.
    asset->releaseSourceData();
    r.scene->addEntities(asset->getEntities(), asset->getEntityCount());
    core::log_info("Loaded {}: {} drawable parts", core::to_utf8(file.filename()),
                   asset->getRenderableEntityCount());
    r.models.push_back(std::move(asset));
    return ModelId{r.models.size() - 1};
}

void Renderer::set_model_transform(ModelId model, const glm::dmat4& render_from_model) {
    filament::TransformManager& transforms = impl_->engine->getTransformManager();
    transforms.setTransform(transforms.getInstance(impl_->models.at(model.index)->getRoot()),
                            to_filament(render_from_model));
}

void Renderer::set_model_visible(ModelId model, bool visible) {
    Impl& r = *impl_;
    const gltfio::FilamentAsset& asset = *r.models.at(model.index);
    if (visible && !r.shows(asset)) {
        r.scene->addEntities(asset.getEntities(), asset.getEntityCount());
    } else if (!visible) {
        r.scene->removeEntities(asset.getEntities(), asset.getEntityCount());
    }
}

void Renderer::set_glass_visible(ModelId model, bool visible) {
    using Culling = filament::MaterialInstance::CullingMode;
    gltfio::FilamentInstance* instance = impl_->models.at(model.index)->getInstance();
    filament::MaterialInstance* const* materials = instance->getMaterialInstances();
    for (std::size_t i = 0; i < instance->getMaterialInstanceCount(); ++i) {
        if (is_glass(*materials[i])) {
            const Culling seen = materials[i]->isDoubleSided() ? Culling::NONE : Culling::BACK;
            materials[i]->setCullingMode(visible ? seen : Culling::FRONT_AND_BACK, Culling::FRONT_AND_BACK);
        }
    }
}

double Renderer::model_size_px(ModelId model) const {
    const Impl& r = *impl_;
    const gltfio::FilamentAsset& asset = *r.models.at(model.index);
    const filament::Aabb box = asset.getBoundingBox();
    const glm::dvec3 centre(box.center().x, box.center().y, box.center().z);
    const glm::dvec3 half_sides(box.extent().x, box.extent().y, box.extent().z);
    filament::TransformManager& transforms = r.engine->getTransformManager();
    const glm::dmat4 render_from_model =
        to_glm(transforms.getWorldTransformAccurate(transforms.getInstance(asset.getRoot())));
    const glm::dvec4 camera_in_model =
        glm::inverse(render_from_model) * to_glm(r.camera->getModelMatrix())[3];
    const glm::dvec3 offset = glm::dvec3(camera_in_model) - centre;
    if (glm::all(glm::lessThanEqual(glm::abs(offset), half_sides))) {
        return std::numeric_limits<double>::infinity();
    }
    const double length = 2.0 * std::max({half_sides.x, half_sides.y, half_sides.z});
    return length / glm::length(offset) * r.size_px.y / 2.0 / std::tan(r.vertical_fov_rad / 2.0);
}

core::Result<NodeId> Renderer::find_node(ModelId model, const std::string& name) {
    Impl& r = *impl_;
    for (std::size_t i = 0; i < r.nodes.size(); ++i) {
        if (r.nodes[i].model == model.index && r.nodes[i].name == name) {
            return NodeId{i}; // Its resting place was recorded the first time.
        }
    }
    gltfio::FilamentAsset& asset = *r.models.at(model.index);
    const utils::Entity entity = asset.getFirstEntityByName(name.c_str());
    if (entity.isNull()) {
        return core::Error{std::format("The model has no part named '{}'", name)};
    }
    filament::TransformManager& transforms = r.engine->getTransformManager();
    const auto world = [&](utils::Entity target) {
        return to_glm(transforms.getWorldTransformAccurate(transforms.getInstance(target)));
    };
    const glm::dmat4 model_from_render = glm::inverse(world(asset.getRoot()));
    ModelNode node{name, model.index, entity};
    node.model_from_rest = model_from_render * world(entity);
    node.parent_from_model =
        glm::inverse(model_from_render * world(transforms.getParent(transforms.getInstance(entity))));
    r.nodes.push_back(std::move(node));
    return NodeId{r.nodes.size() - 1};
}

void Renderer::set_node_motion(NodeId node, const glm::dmat4& motion) {
    const ModelNode& target = impl_->nodes.at(node.index);
    filament::TransformManager& transforms = impl_->engine->getTransformManager();
    transforms.setTransform(transforms.getInstance(target.entity),
                            to_filament(target.parent_from_model * motion * target.model_from_rest));
}

core::Result<OverlayId> Renderer::add_overlay(MaterialId material) {
    Impl& r = *impl_;
    const filament::Material& overlay = *r.materials.at(material.index).material;
    if (!overlay.hasParameter("picture")) {
        return core::Error{std::format("The material '{}' cannot show overlays", overlay.getName())};
    }
    Overlay added{{}, own(*r.engine, overlay.createInstance()), ScopedEntity(*r.engine)};
    filament::RenderableManager::Builder(1)
        .boundingBox({{0.5F, 0.5F, 0.0F}, {0.5F, 0.5F, 0.5F}})
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, r.overlay_vertices.get(),
                  r.overlay_indices.get())
        .material(0, added.instance.get())
        .blendOrder(0, static_cast<std::uint16_t>(r.overlays.size()))
        .globalBlendOrderEnabled(0, true)
        .culling(false)
        .castShadows(false)
        .receiveShadows(false)
        .build(*r.engine, added.entity.get());
    r.engine->getTransformManager().create(added.entity.get());
    r.overlays.push_back(std::move(added));
    return OverlayId{r.overlays.size() - 1};
}

void Renderer::set_overlay(OverlayId overlay, const core::Image& picture, glm::ivec2 left_top_px) {
    Impl& r = *impl_;
    Engine& engine = *r.engine;
    Overlay& target = r.overlays.at(overlay.index);
    const glm::uvec2 size_px(picture.width, picture.height);
    target.picture.show(engine, *target.instance, picture, false);
    const glm::dmat4 placed =
        glm::scale(glm::translate(glm::dmat4(1.0), glm::dvec3(left_top_px, 0.0)), glm::dvec3(size_px, 1.0));
    filament::TransformManager& transforms = engine.getTransformManager();
    transforms.setTransform(transforms.getInstance(target.entity.get()), to_filament(placed));
    if (!r.overlay_scene->hasEntity(target.entity.get())) {
        r.overlay_scene->addEntity(target.entity.get());
    }
}

void Renderer::hide_overlay(OverlayId overlay) {
    impl_->overlay_scene->remove(impl_->overlays.at(overlay.index).entity.get());
}

void Renderer::set_camera(const CameraView& view) {
    impl_->camera->setModelMatrix(to_filament(view.render_from_camera));
    if (view.vertical_fov_rad != impl_->vertical_fov_rad || view.near_m != impl_->near_m) {
        impl_->vertical_fov_rad = view.vertical_fov_rad;
        impl_->near_m = view.near_m;
        impl_->update_projection();
    }
}

void Renderer::resize(glm::uvec2 size_px) {
    impl_->size_px = glm::max(size_px, glm::uvec2(1));
    impl_->view->setViewport({0, 0, impl_->size_px.x, impl_->size_px.y});
    impl_->overlay_view->setViewport({0, 0, impl_->size_px.x, impl_->size_px.y});
    impl_->update_projection();
}

bool Renderer::draw() {
    Impl& r = *impl_;
    r.update_bones();
    if (!r.begin_frame()) {
        return false;
    }
    r.render_views();
    r.renderer->endFrame();
    return true;
}

core::Result<core::Image> Renderer::draw_and_capture() {
    Impl& r = *impl_;
    r.update_bones();
    for (int attempt = 0; !r.begin_frame(); ++attempt) {
        if (attempt == 1000) {
            return core::Error{"The graphics device stopped accepting frames."};
        }
        r.engine->flushAndWait();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    r.render_views();

    core::Image image{r.size_px.x, r.size_px.y, {}};
    image.rgba.resize(std::size_t{4} * image.width * image.height);
    bool complete = false;
    r.renderer->readPixels(
        0, 0, image.width, image.height,
        Texture::PixelBufferDescriptor(
            image.rgba.data(), image.rgba.size(), Texture::Format::RGBA, Texture::Type::UBYTE,
            [](void*, std::size_t, void* user) { *static_cast<bool*>(user) = true; }, &complete));
    r.renderer->endFrame();
    // `image` and `complete` must outlive the read-back, so wait until the callback has run.
    while (!complete) {
        r.engine->flushAndWait();
        r.engine->pumpMessageQueues();
    }
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        image.rgba[i] = 255; // The window's alpha is not meaningful.
    }
    return image;
}

} // namespace circuit::rendering
