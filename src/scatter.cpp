// Scatter: blue-noise placements of plant variants over a square (meadows, lawns, stands). Deterministic per seed.
#include <algorithm>
#include <cmath>

#include "mimea.h"

namespace mimea {

float default_density(const Species& sp, float height) {
    if (sp.scatter_density > 0) return sp.scatter_density;
    const float spacing = std::max(0.05f, 0.5f * std::max(height, 0.1f));  // crowns about half their height apart
    return std::clamp(1.0f / (spacing * spacing), 0.002f, 400.0f);
}

std::vector<Placement> scatter_points(float side, float density, int variants, uint64_t seed, size_t max_count) {
    std::vector<Placement> out;
    if (side <= 0 || density <= 0) return out;
    const size_t target = std::min(max_count, size_t(std::lround(double(density) * side * side)));
    if (target == 0) return out;
    // Dart throwing with a minimum spacing of ~0.6 of the mean spacing: natural (no grid, no clumps), on a grid of
    // cells of size r / sqrt(2) so every cell holds at most one point.
    const float r = 0.6f / std::sqrt(density * float(target) / std::max(1.0f, density * side * side));
    const float cell = r / std::sqrt(2.0f);
    const int n = std::max(1, int(std::ceil(side / cell)));
    std::vector<int> grid(size_t(n) * size_t(n), -1);
    Rng rng(seed * 0x9E3779B97F4A7C15ull + 17);
    const size_t attempts = target * 30;
    for (size_t a = 0; a < attempts && out.size() < target; ++a) {
        const float x = rng.uniform() * side, z = rng.uniform() * side;
        const int gx = std::min(n - 1, int(x / cell)), gz = std::min(n - 1, int(z / cell));
        bool ok = true;
        for (int dz = -2; dz <= 2 && ok; ++dz)
            for (int dx = -2; dx <= 2 && ok; ++dx) {
                const int cx = gx + dx, cz = gz + dz;
                if (cx < 0 || cz < 0 || cx >= n || cz >= n) continue;
                const int k = grid[size_t(cz) * size_t(n) + size_t(cx)];
                if (k >= 0) {
                    const float ex = out[size_t(k)].x + 0.5f * side - x, ez = out[size_t(k)].z + 0.5f * side - z;
                    ok = ex * ex + ez * ez >= r * r;
                }
            }
        if (!ok) continue;
        grid[size_t(gz) * size_t(n) + size_t(gx)] = int(out.size());
        Placement p;
        p.x = x - 0.5f * side, p.z = z - 0.5f * side;
        p.yaw = rng.uniform() * 2.0f * kPi;
        p.scale = 0.85f + 0.3f * rng.uniform();
        p.variant = int(rng.uniform() * float(std::max(1, variants))) % std::max(1, variants);
        out.push_back(p);
    }
    return out;
}

}  // namespace mimea
