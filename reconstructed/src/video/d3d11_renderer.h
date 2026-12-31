#pragma once

#include "asset/font.h"
#include "asset/graphics_mesh.h"
#include "asset/image_buffer.h"
#include "asset/sprite_sheet.h"
#include "math/math3d.h"

#include <cstdint>
#include <memory>
#include <string>

namespace bani::video {

struct Color4 {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct GpuTexture {
    int32_t width = 0;
    int32_t height = 0;
    void* native_tex = nullptr; // ID3D11Texture2D*
    void* native_srv = nullptr; // ID3D11ShaderResourceView*

    ~GpuTexture();
    GpuTexture() = default;
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;
    GpuTexture(GpuTexture&& other) noexcept;
    GpuTexture& operator=(GpuTexture&& other) noexcept;

    bool valid() const { return native_srv != nullptr; }
    void release();
};

struct GpuMesh {
    uint32_t vertex_count = 0;
    uint32_t index_count = 0;
    bool use_32bit_indices = false;
    void* native_vb = nullptr; // ID3D11Buffer*
    void* native_ib = nullptr; // ID3D11Buffer*

    ~GpuMesh();
    GpuMesh() = default;
    GpuMesh(const GpuMesh&) = delete;
    GpuMesh& operator=(const GpuMesh&) = delete;
    GpuMesh(GpuMesh&& other) noexcept;
    GpuMesh& operator=(GpuMesh&& other) noexcept;

    bool valid() const { return native_vb != nullptr && native_ib != nullptr && index_count > 0; }
    void release();
};

// Native Direct3D 11 renderer supporting 3D lit meshes (with depth buffer + diffuse + AO) and 2D UI/font overlays.
class D3D11Renderer {
public:
    D3D11Renderer();
    ~D3D11Renderer();

    D3D11Renderer(const D3D11Renderer&) = delete;
    D3D11Renderer& operator=(const D3D11Renderer&) = delete;

    // Initializes D3D11 with a swapchain bound to hwnd, or headless offscreen RT if hwnd == nullptr.
    bool initialize(void* hwnd, int width, int height);
    bool resize(int width, int height);
    void shutdown();
    bool is_initialized() const;

    int width() const;
    int height() const;
    std::string adapter_name() const;

    // Uploads a decoded Video::ImageBuffer (RGBA8, BC1/DXT1, BC3/DXT5 + mipmaps) to GPU.
    bool create_texture(const asset::ImageBuffer& img, GpuTexture& out);

    // Uploads a solid 1x1 RGBA8 fallback texture (e.g. white AO fallback).
    bool create_solid_texture(uint8_t r, uint8_t g, uint8_t b, uint8_t a, GpuTexture& out);

    // Uploads an RGBA8 buffer to GPU (set dynamic=true to update later via update_dynamic_texture).
    bool create_rgba_texture(int width, int height, const uint8_t* rgba, GpuTexture& out, bool dynamic = false);

    // Updates a dynamic RGBA8 texture in-place (e.g. terrain splat map after placing roads/buildings).
    bool update_dynamic_texture(GpuTexture& tex, const uint8_t* rgba, int width, int height);

    // Uploads LOD `lod_index` of a GraphicsMesh to GPU vertex + index buffers.
    bool create_mesh(const asset::GraphicsMesh& mesh, GpuMesh& out, size_t lod_index = 0);

    // Uploads arbitrary 3D vertex/index data (32-bit indices, e.g., large terrain or water).
    bool create_mesh_raw(const std::vector<asset::Vertex3D>& verts,
                         const std::vector<uint32_t>& indices,
                         GpuMesh& out);

    // Sets the global snow texture (TerrainSnowTexture) used by OpaqueSnowMaterial roofs in winter.
    void set_snow_texture(const GpuTexture* snow_tex);

    // Sets the river reflection texture (Terrain\RiverReflectTexture_resource.crs) used by water shader.
    void set_river_reflect_texture(const GpuTexture* reflect_tex);

    // Starts a frame and clears both color and depth buffers.
    void begin_frame(const Color4& clear_color);

    // Dynamic Directional Shadow Map pass (1024x1024 D32_FLOAT + PCF sampling in 3D & terrain shaders).
    void begin_shadow_pass(const math::Vec3& focus_target,
                           const math::Vec3& sun_dir,
                           float ortho_size = 76.0f);
    void end_shadow_pass();

    // Activates the 3D lit pipeline (Banished shader_opaque_ps + skinning + billboards + roof snow + fog).
    void begin_3d_env(const math::Mat4& view_proj,
                      const math::Vec3& cam_right,
                      const math::Vec3& cam_up,
                      const math::Vec3& sun_dir = {0.45f, -0.65f, 0.75f},
                      float time_sec = 0.0f,
                      float snow_amount = 0.0f,
                      const Color4& fog_color = {0.58f, 0.68f, 0.78f, 0.80f},
                      float fog_start = 48.0f,
                      float fog_end = 145.0f);

    // Convenience overload for simple viewers / tests.
    void begin_3d(const math::Mat4& view_proj, const math::Vec3& sun_dir = {0.45f, -0.65f, 0.75f});

    struct Draw3DOptions {
        const GpuTexture* ao_tex = nullptr;
        const std::vector<math::Mat4>* skin_mats = nullptr;
        bool billboard = false;
        bool roof_snow = false;
        Color4 tint = {1.0f, 1.0f, 1.0f, 1.0f};
    };

    // Draws a 3D mesh with full Banished material features (diffuse, AO, GPU skinning, billboard foliage, roof snow).
    void draw_mesh_ex(const GpuMesh& mesh,
                      const math::Mat4& world,
                      const GpuTexture& diffuse_tex,
                      const Draw3DOptions& opts);

    // Renders a 3D mesh into the active shadow map depth pass (supports static, billboard, and GPU-skinned meshes).
    void draw_shadow_mesh(const GpuMesh& mesh,
                          const math::Mat4& world,
                          const Draw3DOptions& opts = {});

    // Draws a 3D mesh with diffuse texture, optional baked AO texture, and optional tint.
    void draw_mesh(const GpuMesh& mesh,
                   const math::Mat4& world,
                   const GpuTexture& diffuse_tex,
                   const GpuTexture* ao_tex = nullptr,
                   const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f});

    struct TerrainTextures {
        const GpuTexture* grass = nullptr;
        const GpuTexture* dirt = nullptr;
        const GpuTexture* snow = nullptr;
        const GpuTexture* rock = nullptr;
        const GpuTexture* road = nullptr;
        const GpuTexture* splat = nullptr;
    };

    // Draws multi-layer Banished terrain (grass/dirt/tri-planar rock/road/snow + riverbed tint + fog).
    void draw_terrain(const GpuMesh& terrain_mesh, const TerrainTextures& textures);

    // Draws animated translucent Banished river water (scrolling RiverWaterTexture + RiverReflectTexture + fog).
    void draw_water(const GpuMesh& water_mesh, const GpuTexture& water_tex);

    struct Particle3D {
        math::Vec3 pos;
        float size = 0.6f;
        Color4 color = {1.0f, 1.0f, 1.0f, 0.7f};
        float rotation = 0.0f;
    };

    // Draws camera-facing 3D billboard particles (chimney smoke, fire flames, tornado dust).
    void draw_particles_3d(const std::vector<Particle3D>& particles,
                           const GpuTexture& tex,
                           bool additive = false);

    struct WorldVertex {
        math::Vec3 pos;
        float u = 0.0f;
        float v = 0.0f;
        Color4 color = {1.0f, 1.0f, 1.0f, 1.0f};
    };

    // Draws arbitrary alpha-blended 3D triangles in world space (tiled terrain decals, radius rings, path ribbons).
    void draw_world_tris(const std::vector<WorldVertex>& verts,
                         const GpuTexture* tex = nullptr,
                         bool additive = false,
                         bool depth_test = true);

    // Activates the 2D alpha-blended UI/HUD overlay pipeline (depth test OFF).
    void begin_2d();

    void draw_rect(float x, float y, float w, float h, const Color4& color);

    void draw_quad(const GpuTexture& tex,
                   float x, float y, float w, float h,
                   float u0 = 0.0f, float v0 = 0.0f, float u1 = 1.0f, float v1 = 1.0f,
                   const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f});
    void draw_sprite(const GpuTexture& sheet_tex,
                     const asset::SpriteRect& sprite,
                     float x, float y, float scale = 1.0f,
                     const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f});
    void draw_sprite_sized(const GpuTexture& sheet_tex,
                           const asset::SpriteRect& sprite,
                           float x, float y, float w, float h,
                           const Color4& tint = {1.0f, 1.0f, 1.0f, 1.0f});
    void draw_text(const asset::Font& font,
                   const GpuTexture& font_tex,
                   const std::string& text,
                   float x, float y, float scale = 1.0f,
                   const Color4& color = {1.0f, 1.0f, 1.0f, 1.0f});
    static float measure_text_width(const asset::Font& font, const std::string& text, float scale = 1.0f);
    void end_frame(bool vsync = true);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bani::video
