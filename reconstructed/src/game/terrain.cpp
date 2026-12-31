#include "game/terrain.h"

#include <algorithm>
#include <cmath>

namespace bani::game {

namespace {
uint32_t hash2d(int x, int y, uint32_t seed) {
    uint32_t h = seed ^ static_cast<uint32_t>(x) * 374761393u ^ static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float value_noise(float x, float y, uint32_t seed) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const float xf = x - static_cast<float>(xi);
    const float yf = y - static_cast<float>(yi);
    const float u = xf * xf * (3.0f - 2.0f * xf);
    const float v = yf * yf * (3.0f - 2.0f * yf);

    auto rand01 = [seed](int ix, int iy) {
        return static_cast<float>(hash2d(ix, iy, seed) & 0xFFFFu) / 65535.0f;
    };

    const float a = rand01(xi, yi);
    const float b = rand01(xi + 1, yi);
    const float c = rand01(xi, yi + 1);
    const float d = rand01(xi + 1, yi + 1);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

float fbm(float x, float y, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int i = 0; i < 4; ++i) {
        sum += amp * value_noise(x * freq, y * freq, seed + static_cast<uint32_t>(i) * 1013u);
        freq *= 2.0f;
        amp *= 0.5f;
    }
    return sum;
}
} // namespace

void Terrain::generate(int width, int height, uint32_t seed, TerrainStyle style) {
    width_ = width;
    height_ = height;
    seed_ = seed;
    ++revision_;
    heights_.assign(static_cast<size_t>(width + 1) * static_cast<size_t>(height + 1), 0.0f);
    tiles_.assign(static_cast<size_t>(width) * static_cast<size_t>(height), TileState::Free);

    const float cx = static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(height) * 0.5f;
    const float hill_amp = (style == TerrainStyle::Mountains) ? 6.2f : 3.0f;
    const float rim_amp  = (style == TerrainStyle::Mountains) ? 8.5f : 5.5f;

    for (int vy = 0; vy <= height; ++vy) {
        for (int vx = 0; vx <= width; ++vx) {
            const float fx = static_cast<float>(vx);
            const float fy = static_cast<float>(vy);

            // Base valley or mountain terrain height
            float h = 0.8f + (fbm(fx * 0.045f, fy * 0.045f, seed) - 0.5f) * hill_amp;

            // Flatten central starting meadow around (cx, cy) so village placement is natural
            const float dx = (fx - cx) / (static_cast<float>(width) * (style == TerrainStyle::Mountains ? 0.24f : 0.34f));
            const float dy = (fy - cy) / (static_cast<float>(height) * (style == TerrainStyle::Mountains ? 0.24f : 0.34f));
            const float dist2 = dx * dx + dy * dy;
            const float valley_flat = std::exp(-dist2 * 2.2f);
            h = h * (1.0f - valley_flat * 0.78f) + 0.65f * (valley_flat * 0.78f);

            // Rim hills near outer edges
            const float edge_dist = std::min({fx, fy, static_cast<float>(width) - fx, static_cast<float>(height) - fy});
            if (edge_dist < 14.0f) {
                const float t = (14.0f - edge_dist) / 14.0f;
                h += t * t * (rim_amp + fbm(fx * 0.1f, fy * 0.1f, seed + 77u) * 4.5f);
            }

            // Winding Banished river passing south of the starting village
            const float river_y = cy - 16.0f + std::sin(fx * 0.085f + 0.6f) * 5.5f;
            const float d_river = std::abs(fy - river_y);
            const float river_half_w = 4.6f + std::sin(fx * 0.13f) * 0.9f;
            if (d_river < river_half_w + 4.0f) {
                const float t = std::clamp((d_river - river_half_w) / 4.0f, 0.0f, 1.0f);
                const float smooth = t * t * (3.0f - 2.0f * t);
                const float bed = -1.6f + 0.4f * (d_river / (river_half_w + 0.01f));
                h = bed * (1.0f - smooth) + h * smooth;
            }

            // Natural Banished Lakes on Small/Medium/Large maps (width >= 200)
            if (width >= 200) {
                const float lx = cx + static_cast<float>(width) * 0.22f;
                const float ly = cy + static_cast<float>(height) * 0.20f;
                const float dl = std::sqrt((fx - lx) * (fx - lx) + (fy - ly) * (fy - ly));
                if (dl < 16.0f) {
                    const float t = std::clamp((dl - 10.0f) / 6.0f, 0.0f, 1.0f);
                    const float sm = t * t * (3.0f - 2.0f * t);
                    h = -1.2f * (1.0f - sm) + h * sm;
                }
            }

            heights_[static_cast<size_t>(vy) * static_cast<size_t>(width + 1) + static_cast<size_t>(vx)] = h;
        }
    }

    // Classify tiles (Water / Steep / Free)
    for (int ty = 0; ty < height; ++ty) {
        for (int tx = 0; tx < width; ++tx) {
            const float h00 = height_at_vertex(tx, ty);
            const float h10 = height_at_vertex(tx + 1, ty);
            const float h01 = height_at_vertex(tx, ty + 1);
            const float h11 = height_at_vertex(tx + 1, ty + 1);
            const float hmin = std::min({h00, h10, h01, h11});
            const float hmax = std::max({h00, h10, h01, h11});

            if (hmin < 0.05f) {
                set_tile(tx, ty, TileState::Water);
            } else if ((hmax - hmin) > 0.72f) {
                set_tile(tx, ty, TileState::Steep);
            } else {
                set_tile(tx, ty, TileState::Free);
            }
        }
    }
}

void Terrain::load_from_heightmap(int width, int height, const std::vector<float>& vertex_heights, uint32_t seed) {
    const size_t expected = static_cast<size_t>(width + 1) * static_cast<size_t>(height + 1);
    if (width <= 0 || height <= 0 || vertex_heights.size() != expected) {
        generate(std::max(16, width), std::max(16, height), seed);
        return;
    }
    width_ = width;
    height_ = height;
    seed_ = seed;
    ++revision_;
    heights_ = vertex_heights;
    tiles_.assign(static_cast<size_t>(width) * static_cast<size_t>(height), TileState::Free);

    for (int ty = 0; ty < height; ++ty) {
        for (int tx = 0; tx < width; ++tx) {
            const float h00 = height_at_vertex(tx, ty);
            const float h10 = height_at_vertex(tx + 1, ty);
            const float h01 = height_at_vertex(tx, ty + 1);
            const float h11 = height_at_vertex(tx + 1, ty + 1);
            const float hmin = std::min({h00, h10, h01, h11});
            const float hmax = std::max({h00, h10, h01, h11});

            if (hmin < 0.02f) {
                set_tile(tx, ty, TileState::Water);
            } else if ((hmax - hmin) > 0.85f) {
                set_tile(tx, ty, TileState::Steep);
            } else {
                set_tile(tx, ty, TileState::Free);
            }
        }
    }
}

float Terrain::height_at_vertex(int vx, int vy) const {
    vx = std::clamp(vx, 0, width_);
    vy = std::clamp(vy, 0, height_);
    return heights_[static_cast<size_t>(vy) * static_cast<size_t>(width_ + 1) + static_cast<size_t>(vx)];
}

float Terrain::height_at_world(float wx, float wy) const {
    const float clamped_x = std::clamp(wx, 0.0f, static_cast<float>(width_) - 0.001f);
    const float clamped_y = std::clamp(wy, 0.0f, static_cast<float>(height_) - 0.001f);
    const int x0 = static_cast<int>(std::floor(clamped_x));
    const int y0 = static_cast<int>(std::floor(clamped_y));
    const float fx = clamped_x - static_cast<float>(x0);
    const float fy = clamped_y - static_cast<float>(y0);

    const float h00 = height_at_vertex(x0, y0);
    const float h10 = height_at_vertex(x0 + 1, y0);
    const float h01 = height_at_vertex(x0, y0 + 1);
    const float h11 = height_at_vertex(x0 + 1, y0 + 1);
    const float hx0 = h00 + (h10 - h00) * fx;
    const float hx1 = h01 + (h11 - h01) * fx;
    return hx0 + (hx1 - hx0) * fy;
}

math::Vec3 Terrain::normal_at_vertex(int vx, int vy) const {
    const float hl = height_at_vertex(vx - 1, vy);
    const float hr = height_at_vertex(vx + 1, vy);
    const float hd = height_at_vertex(vx, vy - 1);
    const float hu = height_at_vertex(vx, vy + 1);
    return math::Vec3{hl - hr, hd - hu, 2.0f}.normalized();
}

TileState Terrain::tile(int tx, int ty) const {
    if (!in_bounds(tx, ty)) return TileState::Steep;
    return tiles_[static_cast<size_t>(ty) * static_cast<size_t>(width_) + static_cast<size_t>(tx)];
}

void Terrain::set_tile(int tx, int ty, TileState s) {
    if (!in_bounds(tx, ty)) return;
    auto& cell = tiles_[static_cast<size_t>(ty) * static_cast<size_t>(width_) + static_cast<size_t>(tx)];
    if (cell != s) {
        cell = s;
        ++revision_;
    }
}

bool Terrain::is_walkable(int tx, int ty) const {
    if (!in_bounds(tx, ty)) return false;
    const TileState s = tile(tx, ty);
    return s == TileState::Free || s == TileState::Road ||
           s == TileState::StoneRoad || s == TileState::Bridge ||
           s == TileState::Tunnel;
}

bool Terrain::can_place_footprint(int tx, int ty, int fw, int fh,
                                  bool allow_water, bool allow_steep) const {
    bool has_water = false;
    bool has_land = false;
    for (int y = ty; y < ty + fh; ++y) {
        for (int x = tx; x < tx + fw; ++x) {
            if (!in_bounds(x, y)) return false;
            const TileState s = tile(x, y);
            if (is_clearable(s)) {
                has_land = true;
            } else if (allow_water && s == TileState::Water) {
                has_water = true;
            } else if (allow_steep && s == TileState::Steep) {
                has_land = true;
            } else {
                return false;
            }
        }
    }
    if (allow_water) return has_water && has_land;
    return true;
}

void Terrain::build_terrain_mesh(std::vector<asset::Vertex3D>& out_verts,
                                 std::vector<uint32_t>& out_indices) const {
    const size_t stride = static_cast<size_t>(width_ + 1);
    out_verts.resize(stride * static_cast<size_t>(height_ + 1));
    for (int vy = 0; vy <= height_; ++vy) {
        for (int vx = 0; vx <= width_; ++vx) {
            auto& v = out_verts[static_cast<size_t>(vy) * stride + static_cast<size_t>(vx)];
            v.pos = {static_cast<float>(vx), static_cast<float>(vy), height_at_vertex(vx, vy)};
            v.normal = normal_at_vertex(vx, vy);
            v.uv_diffuse = {static_cast<float>(vx) * 0.25f, static_cast<float>(vy) * 0.25f};
            v.uv_ao = {static_cast<float>(vx) / static_cast<float>(width_),
                       static_cast<float>(vy) / static_cast<float>(height_)};
        }
    }

    out_indices.clear();
    out_indices.reserve(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 6);
    for (int ty = 0; ty < height_; ++ty) {
        for (int tx = 0; tx < width_; ++tx) {
            const uint32_t i00 = static_cast<uint32_t>(ty * (width_ + 1) + tx);
            const uint32_t i10 = i00 + 1;
            const uint32_t i01 = i00 + static_cast<uint32_t>(width_ + 1);
            const uint32_t i11 = i01 + 1;
            out_indices.push_back(i00);
            out_indices.push_back(i10);
            out_indices.push_back(i11);
            out_indices.push_back(i00);
            out_indices.push_back(i11);
            out_indices.push_back(i01);
        }
    }
}

void Terrain::build_water_mesh(std::vector<asset::Vertex3D>& out_verts,
                               std::vector<uint32_t>& out_indices) const {
    const float w = static_cast<float>(width_);
    const float h = static_cast<float>(height_);
    const float z = -0.05f;
    out_verts.assign(4, asset::Vertex3D{});
    out_verts[0].pos = {0.0f, 0.0f, z}; out_verts[0].normal = {0.0f, 0.0f, 1.0f}; out_verts[0].uv_diffuse = {0.0f, 0.0f};             out_verts[0].uv_ao = {0.0f, 0.0f};
    out_verts[1].pos = {w,    0.0f, z}; out_verts[1].normal = {0.0f, 0.0f, 1.0f}; out_verts[1].uv_diffuse = {w * 0.12f, 0.0f};        out_verts[1].uv_ao = {1.0f, 0.0f};
    out_verts[2].pos = {w,    h,    z}; out_verts[2].normal = {0.0f, 0.0f, 1.0f}; out_verts[2].uv_diffuse = {w * 0.12f, h * 0.12f};   out_verts[2].uv_ao = {1.0f, 1.0f};
    out_verts[3].pos = {0.0f, h,    z}; out_verts[3].normal = {0.0f, 0.0f, 1.0f}; out_verts[3].uv_diffuse = {0.0f, h * 0.12f};        out_verts[3].uv_ao = {0.0f, 1.0f};
    out_indices = {0, 1, 2, 0, 2, 3};
}

void Terrain::build_splat_rgba(std::vector<uint8_t>& out_rgba, int& out_w, int& out_h) const {
    // Cap splat map at 512x512 so Large 512x512 maps stay fast & low-VRAM while 96x96 keeps 192x192!
    out_w = std::min(512, width_ * 2);
    out_h = std::min(512, height_ * 2);
    out_rgba.assign(static_cast<size_t>(out_w) * static_cast<size_t>(out_h) * 4, 0);

    auto to_u8 = [](float v) -> uint8_t {
        return static_cast<uint8_t>(std::clamp(v * 255.0f, 0.0f, 255.0f));
    };

    const float scale_x = static_cast<float>(width_) / static_cast<float>(out_w);
    const float scale_y = static_cast<float>(height_) / static_cast<float>(out_h);

    for (int py = 0; py < out_h; ++py) {
        const float wy = (static_cast<float>(py) + 0.5f) * scale_y;
        const int ty = std::clamp(static_cast<int>(wy), 0, height_ - 1);
        for (int px = 0; px < out_w; ++px) {
            const float wx = (static_cast<float>(px) + 0.5f) * scale_x;
            const int tx = std::clamp(static_cast<int>(wx), 0, width_ - 1);

            const float h = height_at_world(wx, wy);
            const math::Vec3 n = normal_at_vertex(tx, ty);
            const TileState st = tile(tx, ty);

            // R: Ground ambient occlusion (subtle darkening under buildings & trees)
            float ao = 1.0f;
            if (st == TileState::Building) ao = 0.72f;
            else if (st == TileState::Tree) ao = 0.88f;

            // G: Rock weight on steep slopes and high rim ridges (tri-planar in shader_terrain_ps)
            float rock = std::clamp((1.0f - n.z - 0.055f) * 6.5f, 0.0f, 1.0f);
            if (h > 3.6f) {
                rock = std::max(rock, std::clamp((h - 3.6f) * 0.45f, 0.0f, 0.85f));
            }

            // B: Dirt weight (riverbanks, building footprints + worn perimeter, organic patches)
            float dirt = 0.0f;
            if (h < 0.42f) {
                dirt = std::clamp((0.42f - h) * 2.2f, 0.0f, 1.0f);
            }
            if (st == TileState::Building) {
                dirt = std::max(dirt, 0.88f);
            } else {
                // Soft dirt halo right next to buildings
                bool near_bldg = false;
                for (int dy = -1; dy <= 1 && !near_bldg; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (tile(tx + dx, ty + dy) == TileState::Building) {
                            near_bldg = true;
                            break;
                        }
                    }
                }
                if (near_bldg) dirt = std::max(dirt, 0.45f);
            }
            const float patch = fbm(wx * 0.14f, wy * 0.14f, seed_ + 551u);
            if (patch > 0.60f) {
                dirt = std::max(dirt, std::clamp((patch - 0.60f) * 2.5f, 0.0f, 0.55f));
            }

            // A: Road weight (visible DirtRoad / StoneRoad paths!)
            float road = (st == TileState::Road || st == TileState::StoneRoad) ? 1.0f : 0.0f;
            if (st == TileState::StoneRoad) {
                rock = std::max(rock, 0.75f);
                road = 0.65f;
            } else if (st == TileState::Road) {
                dirt = std::max(dirt, 0.65f);
            }

            const size_t idx = (static_cast<size_t>(py) * static_cast<size_t>(out_w) + static_cast<size_t>(px)) * 4;
            out_rgba[idx + 0] = to_u8(ao);
            out_rgba[idx + 1] = to_u8(rock);
            out_rgba[idx + 2] = to_u8(dirt);
            out_rgba[idx + 3] = to_u8(road);
        }
    }
}

void Terrain::build_minimap_rgba(std::vector<uint8_t>& out_rgba) const {
    out_rgba.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4, 255);
    for (int ty = 0; ty < height_; ++ty) {
        // Flip Y so north (+Y) appears at top of minimap
        const int py = (height_ - 1) - ty;
        for (int tx = 0; tx < width_; ++tx) {
            const TileState st = tile(tx, ty);
            const float h = height_at_world(static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f);
            uint8_t r = 74, g = 114, b = 58;
            if (st == TileState::Water) {
                r = 34; g = 88; b = 132;
            } else if (st == TileState::Bridge) {
                r = 168; g = 122; b = 68;
            } else if (st == TileState::Tunnel) {
                r = 92; g = 88; b = 112;
            } else if (st == TileState::Building) {
                r = 224; g = 178; b = 76;
            } else if (st == TileState::Road) {
                r = 156; g = 128; b = 88;
            } else if (st == TileState::StoneRoad) {
                r = 176; g = 178; b = 182;
            } else if (st == TileState::Tree) {
                r = 42; g = 78; b = 38;
            } else if (st == TileState::Stone || st == TileState::Iron) {
                r = 132; g = 130; b = 128;
            } else if (st == TileState::Steep || h > 3.2f) {
                r = 112; g = 104; b = 94;
            }
            const size_t idx = (static_cast<size_t>(py) * static_cast<size_t>(width_) + static_cast<size_t>(tx)) * 4;
            out_rgba[idx + 0] = r;
            out_rgba[idx + 1] = g;
            out_rgba[idx + 2] = b;
            out_rgba[idx + 3] = 255;
        }
    }
}

RayHit Terrain::raycast(const math::Vec3& ray_origin, const math::Vec3& ray_dir, float max_dist) const {
    RayHit res;
    const math::Vec3 d = ray_dir.normalized();
    const float step = 0.45f;
    float prev_t = 0.0f;
    float prev_diff = 1.0f;

    for (float t = step; t <= max_dist; t += step) {
        const math::Vec3 p = ray_origin + d * t;
        if (p.x < 0.0f || p.y < 0.0f || p.x >= static_cast<float>(width_) || p.y >= static_cast<float>(height_)) {
            prev_t = t;
            continue;
        }
        const float th = height_at_world(p.x, p.y);
        const float diff = p.z - th;
        if (diff <= 0.0f && prev_diff > 0.0f) {
            // Binary refine
            float lo = prev_t;
            float hi = t;
            for (int it = 0; it < 6; ++it) {
                const float mid = (lo + hi) * 0.5f;
                const math::Vec3 mp = ray_origin + d * mid;
                if (mp.z - height_at_world(mp.x, mp.y) > 0.0f) lo = mid;
                else hi = mid;
            }
            const math::Vec3 hit_p = ray_origin + d * ((lo + hi) * 0.5f);
            res.hit = true;
            res.world_pos = hit_p;
            res.tx = std::clamp(static_cast<int>(std::floor(hit_p.x)), 0, width_ - 1);
            res.ty = std::clamp(static_cast<int>(std::floor(hit_p.y)), 0, height_ - 1);
            return res;
        }
        prev_t = t;
        prev_diff = diff;
    }
    return res;
}

} // namespace bani::game
