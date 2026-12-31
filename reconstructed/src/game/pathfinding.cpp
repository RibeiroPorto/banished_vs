#include "game/pathfinding.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_map>

namespace bani::game {

namespace {
struct OpenNode {
    float f = 0.0f;
    int idx = 0;
    bool operator>(const OpenNode& o) const { return f > o.f; }
};

float heuristic(GridPos a, GridPos b) {
    const float dx = static_cast<float>(std::abs(a.x - b.x));
    const float dy = static_cast<float>(std::abs(a.y - b.y));
    return std::max(dx, dy) + 0.41421356f * std::min(dx, dy);
}
} // namespace

bool Pathfinder::find_path(const Terrain& terrain,
                           GridPos start,
                           GridPos goal,
                           std::vector<GridPos>& out_path,
                           bool allow_adjacent,
                           int max_expansions) {
    out_path.clear();
    const int w = terrain.width();
    const int h = terrain.height();
    if (!terrain.in_bounds(start.x, start.y) || !terrain.in_bounds(goal.x, goal.y)) {
        return false;
    }

    auto to_idx = [w](int x, int y) { return y * w + x; };
    auto is_goal = [&](GridPos p) {
        if (p == goal) return true;
        if (allow_adjacent && std::abs(p.x - goal.x) <= 1 && std::abs(p.y - goal.y) <= 1) {
            return terrain.is_walkable(p.x, p.y);
        }
        return false;
    };

    if (is_goal(start)) {
        out_path.push_back(start);
        return true;
    }

    const int total = w * h;
    std::vector<float> g_score(static_cast<size_t>(total), std::numeric_limits<float>::infinity());
    std::vector<int> came_from(static_cast<size_t>(total), -1);
    std::vector<uint8_t> closed(static_cast<size_t>(total), 0);

    std::priority_queue<OpenNode, std::vector<OpenNode>, std::greater<OpenNode>> open;
    const int start_idx = to_idx(start.x, start.y);
    g_score[static_cast<size_t>(start_idx)] = 0.0f;
    open.push({heuristic(start, goal), start_idx});

    static constexpr int dx8[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int dy8[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    static constexpr float cost8[8] = {1.0f, 1.0f, 1.0f, 1.0f, 1.4142f, 1.4142f, 1.4142f, 1.4142f};

    int expansions = 0;
    int reached_idx = -1;

    while (!open.empty() && expansions < max_expansions) {
        const OpenNode cur = open.top();
        open.pop();
        if (closed[static_cast<size_t>(cur.idx)]) continue;
        closed[static_cast<size_t>(cur.idx)] = 1;
        ++expansions;

        const GridPos cp{cur.idx % w, cur.idx / w};
        if (is_goal(cp)) {
            reached_idx = cur.idx;
            break;
        }

        for (int dir = 0; dir < 8; ++dir) {
            const int nx = cp.x + dx8[dir];
            const int ny = cp.y + dy8[dir];
            if (!terrain.in_bounds(nx, ny)) continue;

            const bool is_end_exact = (nx == goal.x && ny == goal.y);
            if (!terrain.is_walkable(nx, ny) && !is_end_exact) continue;

            // Prevent cutting diagonally across blocked corners
            if (dir >= 4) {
                if (!terrain.is_walkable(cp.x + dx8[dir], cp.y) ||
                    !terrain.is_walkable(cp.x, cp.y + dy8[dir])) {
                    continue;
                }
            }

            const int nidx = to_idx(nx, ny);
            if (closed[static_cast<size_t>(nidx)]) continue;

            float step_cost = cost8[dir];
            const TileState ntile = terrain.tile(nx, ny);
            if (ntile == TileState::StoneRoad) {
                step_cost *= 0.56f; // Stone roads are fastest in Banished
            } else if (ntile == TileState::Road) {
                step_cost *= 0.72f; // Dirt roads give speed bonus
            } else if (ntile == TileState::Bridge) {
                step_cost *= 0.80f; // Wooden bridges cross rivers smoothly
            } else if (ntile == TileState::Tunnel) {
                step_cost *= 0.78f; // Mountain tunnels pass straight through steep rock!
            }

            const float tentative_g = g_score[static_cast<size_t>(cur.idx)] + step_cost;
            if (tentative_g < g_score[static_cast<size_t>(nidx)]) {
                came_from[static_cast<size_t>(nidx)] = cur.idx;
                g_score[static_cast<size_t>(nidx)] = tentative_g;
                open.push({tentative_g + heuristic({nx, ny}, goal), nidx});
            }
        }
    }

    if (reached_idx < 0) return false;

    int curr = reached_idx;
    while (curr != -1) {
        out_path.push_back({curr % w, curr / w});
        curr = came_from[static_cast<size_t>(curr)];
    }
    std::reverse(out_path.begin(), out_path.end());
    return !out_path.empty();
}

} // namespace bani::game
