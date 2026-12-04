#include "Luma/Terrain/TerrainData.h"

#include <algorithm>
#include <cmath>

namespace Luma::Terrain {
namespace {

f32 Smoothstep(f32 a, f32 b, f32 x) {
    if (std::abs(b - a) < 1e-6f) return x < a ? 0.0f : 1.0f;
    const f32 t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 1 inside [lo, hi], smoothly fading to 0 across `blend` on each side.
f32 Band(f32 x, f32 lo, f32 hi, f32 blend) {
    if (hi < lo) std::swap(lo, hi);
    if (blend <= 0.0f) return (x >= lo && x <= hi) ? 1.0f : 0.0f;
    const f32 rise = Smoothstep(lo - blend, lo, x);
    const f32 fall = 1.0f - Smoothstep(hi, hi + blend, x);
    return std::clamp(std::min(rise, fall), 0.0f, 1.0f);
}

Math::Vec3 Normalize(const Math::Vec3& v) {
    const f32 len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-8f) return {0.0f, 1.0f, 0.0f};
    return {v.x / len, v.y / len, v.z / len};
}

}  // namespace

void TerrainData::Create(const TerrainConfig& config) {
    m_config = config;
    const usize count = static_cast<usize>(config.VertsX()) * config.VertsY();
    m_heights.assign(count, kHeightMidpoint);
    m_layers.clear();
    m_weights.clear();

    TerrainLayer base;
    base.name = "Base";
    base.baseWeight = 1.0f;
    m_layers.push_back(base);
    m_weights.emplace_back(count, static_cast<u8>(255));  // fully base
    m_revision = 1;
}

void TerrainData::SetWorldHeight(u32 vx, u32 vy, f32 world) {
    const f32 normalized = std::clamp(world / m_config.heightScale, -1.0f, 1.0f);
    const f32 raw = static_cast<f32>(kHeightMidpoint) + normalized * static_cast<f32>(kHeightMidpoint);
    m_heights[Index(vx, vy)] = static_cast<u16>(std::clamp(raw, 0.0f, 65535.0f));
}

f32 TerrainData::SampleWorldHeight(f32 localX, f32 localZ) const {
    if (m_heights.empty()) return 0.0f;
    const f32 gx = std::clamp((localX + m_config.ExtentX() * 0.5f) / m_config.quadSize,
                              0.0f, static_cast<f32>(m_config.QuadsX()));
    const f32 gz = std::clamp((localZ + m_config.ExtentY() * 0.5f) / m_config.quadSize,
                              0.0f, static_cast<f32>(m_config.QuadsY()));
    const u32 x0 = static_cast<u32>(std::floor(gx));
    const u32 z0 = static_cast<u32>(std::floor(gz));
    const u32 x1 = std::min(x0 + 1, m_config.VertsX() - 1);
    const u32 z1 = std::min(z0 + 1, m_config.VertsY() - 1);
    const f32 fx = gx - static_cast<f32>(x0);
    const f32 fz = gz - static_cast<f32>(z0);
    const f32 h00 = WorldHeight(x0, z0), h10 = WorldHeight(x1, z0);
    const f32 h01 = WorldHeight(x0, z1), h11 = WorldHeight(x1, z1);
    const f32 top = h00 + (h10 - h00) * fx;
    const f32 bot = h01 + (h11 - h01) * fx;
    return top + (bot - top) * fz;
}

bool TerrainData::Raycast(const Math::Vec3& origin, const Math::Vec3& direction, f32 maxDistance,
                          Math::Vec3& hit) const {
    if (m_heights.empty()) return false;
    const f32 len = std::sqrt(direction.x * direction.x + direction.y * direction.y +
                              direction.z * direction.z);
    if (len < 1e-8f) return false;
    const Math::Vec3 d{direction.x / len, direction.y / len, direction.z / len};
    const f32 hx = m_config.ExtentX() * 0.5f, hz = m_config.ExtentY() * 0.5f;

    // Clip the ray to the landscape's XZ footprint (slab test) so marching only
    // covers the part of the ray above the terrain.
    f32 t0 = 0.0f, t1 = maxDistance;
    auto slab = [&](f32 o, f32 dir, f32 lo, f32 hi) {
        if (std::abs(dir) < 1e-8f) return o >= lo && o <= hi;
        f32 a = (lo - o) / dir, b = (hi - o) / dir;
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        return t0 <= t1;
    };
    if (!slab(origin.x, d.x, -hx, hx) || !slab(origin.z, d.z, -hz, hz)) return false;

    auto above = [&](f32 t) {
        const f32 x = origin.x + d.x * t, z = origin.z + d.z * t;
        return origin.y + d.y * t - SampleWorldHeight(x, z);
    };
    // Quarter-quad steps: fine enough that a sculpted ridge is never skipped.
    const f32 step = std::max(m_config.quadSize * 0.25f, 1e-3f);
    f32 prevT = t0;
    if (above(t0) < 0.0f) {  // starts under the surface: report the entry point
        hit = {origin.x + d.x * t0, SampleWorldHeight(origin.x + d.x * t0, origin.z + d.z * t0),
               origin.z + d.z * t0};
        return true;
    }
    for (f32 t = t0 + step; t <= t1 + step; t += step) {
        const f32 tc = std::min(t, t1);
        const f32 cur = above(tc);
        if (cur <= 0.0f) {
            // Bisect between the last point above and this one below.
            f32 lo = prevT, hi = tc;
            for (int i = 0; i < 24; ++i) {
                const f32 mid = (lo + hi) * 0.5f;
                (above(mid) > 0.0f ? lo : hi) = mid;
            }
            const f32 x = origin.x + d.x * hi, z = origin.z + d.z * hi;
            hit = {x, SampleWorldHeight(x, z), z};
            return true;
        }
        prevT = tc;
        if (tc >= t1) break;
    }
    return false;
}

Math::Vec3 TerrainData::NormalAt(u32 vx, u32 vy) const {
    const u32 xl = vx > 0 ? vx - 1 : vx;
    const u32 xr = std::min(vx + 1, m_config.VertsX() - 1);
    const u32 zd = vy > 0 ? vy - 1 : vy;
    const u32 zu = std::min(vy + 1, m_config.VertsY() - 1);
    const f32 hL = WorldHeight(xl, vy), hR = WorldHeight(xr, vy);
    const f32 hD = WorldHeight(vx, zd), hU = WorldHeight(vx, zu);
    const f32 spanX = static_cast<f32>(xr - xl) * m_config.quadSize;
    const f32 spanZ = static_cast<f32>(zu - zd) * m_config.quadSize;
    // Gradient-based normal; y is kept positive (up).
    return Normalize({(hL - hR), (spanX + spanZ) * 0.5f, (hD - hU)});
}

f32 TerrainData::SlopeDegrees(u32 vx, u32 vy) const {
    const Math::Vec3 n = NormalAt(vx, vy);
    const f32 up = std::clamp(n.y, 0.0f, 1.0f);
    return std::acos(up) * (180.0f / 3.14159265358979323846f);
}

Math::Vec3 TerrainData::VertexPosition(u32 vx, u32 vy) const {
    return {-m_config.ExtentX() * 0.5f + static_cast<f32>(vx) * m_config.quadSize,
            WorldHeight(vx, vy),
            -m_config.ExtentY() * 0.5f + static_cast<f32>(vy) * m_config.quadSize};
}

bool TerrainData::Adopt(const TerrainConfig& cfg, std::vector<u16> heights,
                        std::vector<TerrainLayer> layers, std::vector<std::vector<u8>> weights) {
    const usize count = static_cast<usize>(cfg.VertsX()) * cfg.VertsY();
    if (heights.size() != count) return false;
    if (layers.empty() || layers.size() != weights.size()) return false;
    for (const auto& w : weights)
        if (w.size() != count) return false;
    m_config = cfg;
    m_heights = std::move(heights);
    m_layers = std::move(layers);
    m_weights = std::move(weights);
    ++m_revision;
    return true;
}

usize TerrainData::AddLayer(const TerrainLayer& layer) {
    m_layers.push_back(layer);
    m_weights.emplace_back(static_cast<usize>(m_config.VertsX()) * m_config.VertsY(),
                           static_cast<u8>(0));
    return m_layers.size() - 1;
}

f32 TerrainData::EvaluateAutoWeight(usize layer, u32 vx, u32 vy) const {
    const TerrainLayer& l = m_layers[layer];
    f32 w = l.baseWeight;
    const bool anyRule = l.autoRule.heightEnabled || l.autoRule.slopeEnabled;
    if (anyRule) {
        f32 f = 1.0f;
        if (l.autoRule.heightEnabled)
            f *= Band(WorldHeight(vx, vy), l.autoRule.minHeight, l.autoRule.maxHeight,
                      l.autoRule.heightBlend);
        if (l.autoRule.slopeEnabled)
            f *= Band(SlopeDegrees(vx, vy), l.autoRule.minSlopeDeg, l.autoRule.maxSlopeDeg,
                      l.autoRule.slopeBlendDeg);
        w = std::max(w, f);
    }
    return std::clamp(w, 0.0f, 1.0f);
}

void TerrainData::BakeAutoLayers() {
    const u32 vx = m_config.VertsX(), vy = m_config.VertsY();
    for (usize l = 0; l < m_layers.size(); ++l)
        for (u32 y = 0; y < vy; ++y)
            for (u32 x = 0; x < vx; ++x)
                m_weights[l][Index(x, y)] =
                    static_cast<u8>(std::lround(EvaluateAutoWeight(l, x, y) * 255.0f));
    NormalizeWeights();
    ++m_revision;
}

void TerrainData::NormalizeWeights() {
    if (m_weights.empty()) return;
    const usize count = m_weights[0].size();
    const usize layers = m_weights.size();
    for (usize i = 0; i < count; ++i) {
        u32 sum = 0;
        for (usize l = 0; l < layers; ++l) sum += m_weights[l][i];
        if (sum == 0) {
            for (usize l = 0; l < layers; ++l) m_weights[l][i] = (l == 0) ? 255 : 0;
            continue;
        }
        u32 assigned = 0;
        usize maxLayer = 0;
        u32 maxVal = 0;
        for (usize l = 0; l < layers; ++l) {
            const u32 v = static_cast<u32>(std::lround(m_weights[l][i] * 255.0 / sum));
            m_weights[l][i] = static_cast<u8>(std::min<u32>(v, 255));
            assigned += m_weights[l][i];
            if (m_weights[l][i] > maxVal) { maxVal = m_weights[l][i]; maxLayer = l; }
        }
        // Push the rounding remainder onto the dominant layer so columns sum to 255.
        const i32 remainder = 255 - static_cast<i32>(assigned);
        const i32 fixed = static_cast<i32>(m_weights[maxLayer][i]) + remainder;
        m_weights[maxLayer][i] = static_cast<u8>(std::clamp(fixed, 0, 255));
    }
}

}  // namespace Luma::Terrain
