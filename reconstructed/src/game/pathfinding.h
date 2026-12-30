#pragma once

#include "game/terrain.h"

#include <utility>
#include <vector>

namespace bani::game {

struct GridPos {
    int x = 0;
    int y = 0;
    bool operator==(const GridPos& o) const { return x == o.x && y == o.y; }
    bool operator!=(const GridPos& o) const { return !(*this == o); }
};

// 8-directional A* pathfinder on the Terrain tile grid (respects water, steep hills, and buildings).
class Pathfinder {
public:
    // Finds a path from `start` to `goal` (or an adjacent walkable tile if `allow_adjacent` is true).
    static bool find_path(const Terrain& terrain,
                          GridPos start,
                          GridPos goal,
                          std::vector<GridPos>& out_path,
                          bool allow_adjacent = true,
                          int max_expansions = 4096);
};

} // namespace bani::game
