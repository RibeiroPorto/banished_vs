#pragma once

#include "asset/graphics_mesh.h"
#include "math/math3d.h"

#include <cstdint>
#include <vector>

namespace bani::game {

enum class TileState : uint8_t {
    Free = 0,
    Water = 1,
    Steep = 2,
    Tree = 3,
    Stone = 4,
    Iron = 5,
    Building = 6,
    Road = 7,
    StoneRoad = 8,
    Bridge = 9,
    Tunnel = 10,
};

enum class TerrainStyle : uint8_t {
    Valleys = 0,
    Mountains = 1,
};

struct RayHit {
    bool hit = false;
    int tx = 0;
    int ty = 0;
    math::Vec3 world_pos;
};

// Procedural Banished-style Z-up terrain grid (1 tile = 1.0 world unit) with river and raycast picking.
class Terrain {
public:
    void generate(int width, int height, uint32_t seed, TerrainStyle style = TerrainStyle::Valleys);
    void load_from_heightmap(int width, int height, const std::vector<float>& vertex_heights, uint32_t seed);

    int width() const { return width_; }
    int height() const { return height_; }
    uint32_t seed() const { return seed_; }
    uint32_t revision() const { return revision_; }

    bool in_bounds(int tx, int ty) const {
        return tx >= 0 && ty >= 0 && tx < width_ && ty < height_;
    }

    float height_at_vertex(int vx, int vy) const;
    float height_at_world(float wx, float wy) const;
    math::Vec3 normal_at_vertex(int vx, int vy) const;

    TileState tile(int tx, int ty) const;
    void set_tile(int tx, int ty, TileState s);

    bool is_walkable(int tx, int ty) const;
    static bool is_clearable(TileState s) {
        return s == TileState::Free || s == TileState::Tree || s == TileState::Stone || s == TileState::Iron;
    }
    bool can_place_footprint(int tx, int ty, int fw, int fh,
                             bool allow_water = false, bool allow_steep = false) const;

    // Builds 3D vertex/index buffers for terrain ground and river water plane.
    void build_terrain_mesh(std::vector<asset::Vertex3D>& out_verts,
                            std::vector<uint32_t>& out_indices) const;
    void build_water_mesh(std::vector<asset::Vertex3D>& out_verts,
                          std::vector<uint32_t>& out_indices) const;

    // Builds an RGBA8 terrain splat map (R=AO, G=Rock, B=Dirt, A=Road) matching shader_terrain_ps.asm.
    void build_splat_rgba(std::vector<uint8_t>& out_rgba, int& out_w, int& out_h) const;

    // Builds a width x height RGBA8 top-down minimap texture (river, hills, forest, roads, bridges, buildings).
    void build_minimap_rgba(std::vector<uint8_t>& out_rgba) const;

    // Raycasts a world-space ray (origin, dir) against the terrain surface.
    RayHit raycast(const math::Vec3& ray_origin, const math::Vec3& ray_dir, float max_dist = 200.0f) const;

private:
    int width_ = 0;
    int height_ = 0;
    uint32_t seed_ = 0;
    uint32_t revision_ = 0;
    std::vector<float> heights_; // (width+1) * (height+1)
    std::vector<TileState> tiles_; // width * height
};

} // namespace bani::game
