#include "Luma/Asset/LumeXThumbnailRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/Serialization/Json.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Luma {
namespace {

std::string LowerExtension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    for (char& c : ext) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return ext;
}

Math::Vec4 ParseColorArray(const SerialValue* arr, Math::Vec4 fallback) {
    if (!arr || !arr->IsArray() || arr->Size() < 3) return fallback;
    return {
        static_cast<f32>(arr->At(0).AsFloat(fallback.x)),
        static_cast<f32>(arr->At(1).AsFloat(fallback.y)),
        static_cast<f32>(arr->At(2).AsFloat(fallback.z)),
        arr->Size() >= 4 ? static_cast<f32>(arr->At(3).AsFloat(fallback.w)) : 1.0f,
    };
}

void AddGlowDot(std::vector<f32>& accum, u32 w, u32 h, f32 cx, f32 cy, f32 radius,
                const Math::Vec4& color, f32 intensity) {
    const int minX = std::max(0, static_cast<int>(std::floor(cx - radius)));
    const int maxX = std::min(static_cast<int>(w) - 1, static_cast<int>(std::ceil(cx + radius)));
    const int minY = std::max(0, static_cast<int>(std::floor(cy - radius)));
    const int maxY = std::min(static_cast<int>(h) - 1, static_cast<int>(std::ceil(cy + radius)));
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const f32 dx = (static_cast<f32>(x) + 0.5f) - cx;
            const f32 dy = (static_cast<f32>(y) + 0.5f) - cy;
            const f32 d = std::sqrt(dx * dx + dy * dy) / std::max(radius, 0.001f);
            if (d >= 1.0f) continue;
            const f32 falloff = (1.0f - d) * (1.0f - d);
            const f32 k = falloff * intensity * color.w;
            const size_t idx = (static_cast<size_t>(y) * w + static_cast<size_t>(x)) * 3;
            accum[idx + 0] += color.x * k;
            accum[idx + 1] += color.y * k;
            accum[idx + 2] += color.z * k;
        }
    }
}

}  // namespace

bool LumeXThumbnailRenderer::CanRender(const AssetId& assetId, const std::filesystem::path& nativePath) const {
    (void)assetId;
    std::error_code ec;
    if (!std::filesystem::exists(nativePath, ec)) return false;
    const std::string ext = LowerExtension(nativePath);
    return ext == ".lumex" || ext == ".lmuex";
}

bool LumeXThumbnailRenderer::RenderThumbnail(const AssetId& assetId, const std::filesystem::path& nativePath,
                                             const std::filesystem::path& outputPath, u32 width, u32 height) {
    (void)assetId;
    if (width == 0 || height == 0) return false;

    Math::Vec4 cStart{1.0f, 0.55f, 0.15f, 1.0f};
    Math::Vec4 cEnd{0.35f, 0.65f, 1.0f, 0.85f};
    std::ifstream in(nativePath, std::ios::binary);
    if (in) {
        std::ostringstream ss;
        ss << in.rdbuf();
        std::string err;
        if (auto root = ParseJson(ss.str(), &err); root && root->IsObject()) {
            if (const auto* emitters = root->Find("emitters"); emitters && emitters->IsArray() && emitters->Size() > 0) {
                const auto& e0 = emitters->At(0);
                if (e0.IsObject()) {
                    cStart = ParseColorArray(e0.Find("colorStart"), cStart);
                    cEnd = ParseColorArray(e0.Find("colorEnd"), cEnd);
                }
            }
        }
    }
    if (cEnd.w < 0.15f) cEnd.w = 0.6f;

    std::vector<f32> accum(static_cast<size_t>(width) * height * 3, 0.0f);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const f32 nx = (static_cast<f32>(x) / static_cast<f32>(width)) * 2.0f - 1.0f;
            const f32 ny = (static_cast<f32>(y) / static_cast<f32>(height)) * 2.0f - 1.0f;
            const f32 vig = std::clamp(1.0f - 0.35f * (nx * nx + ny * ny), 0.55f, 1.0f);
            const size_t idx = (static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 3;
            accum[idx + 0] = 0.08f * vig;
            accum[idx + 1] = 0.09f * vig;
            accum[idx + 2] = 0.12f * vig;
        }
    }

    const f32 cx = static_cast<f32>(width) * 0.5f;
    const f32 cy = static_cast<f32>(height) * 0.55f;
    const f32 scale = static_cast<f32>(std::min(width, height)) / 128.0f;

    // Core glow
    AddGlowDot(accum, width, height, cx, cy, 42.0f * scale, cStart, 0.85f);
    AddGlowDot(accum, width, height, cx, cy, 18.0f * scale, {1.0f, 0.95f, 0.85f, 1.0f}, 0.75f);

    // Rising / bursting particles
    struct Dot { f32 dx, dy, r, t, inten; };
    const std::array<Dot, 14> dots{{
        {-18.0f, -14.0f, 11.0f, 0.25f, 0.8f},
        {16.0f, -20.0f, 10.0f, 0.35f, 0.75f},
        {-6.0f, -30.0f, 9.0f, 0.55f, 0.8f},
        {24.0f, -4.0f, 8.0f, 0.45f, 0.7f},
        {-28.0f, 4.0f, 8.5f, 0.50f, 0.7f},
        {8.0f, -42.0f, 7.5f, 0.75f, 0.75f},
        {-18.0f, -40.0f, 6.5f, 0.80f, 0.65f},
        {30.0f, -28.0f, 6.0f, 0.85f, 0.65f},
        {-34.0f, -20.0f, 6.0f, 0.85f, 0.6f},
        {0.0f, -52.0f, 5.5f, 0.95f, 0.65f},
        {14.0f, 12.0f, 7.0f, 0.30f, 0.6f},
        {-14.0f, 14.0f, 7.0f, 0.30f, 0.6f},
        {38.0f, 10.0f, 4.5f, 0.90f, 0.55f},
        {-38.0f, 12.0f, 4.5f, 0.90f, 0.55f},
    }};
    for (const auto& d : dots) {
        Math::Vec4 c{
            cStart.x * (1.0f - d.t) + cEnd.x * d.t,
            cStart.y * (1.0f - d.t) + cEnd.y * d.t,
            cStart.z * (1.0f - d.t) + cEnd.z * d.t,
            1.0f,
        };
        AddGlowDot(accum, width, height, cx + d.dx * scale, cy + d.dy * scale, d.r * scale, c, d.inten);
    }

    std::vector<u8> pixels(static_cast<size_t>(width) * height * 4, 255);
    for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i) {
        for (int ch = 0; ch < 3; ++ch) {
            const f32 hdr = accum[i * 3 + ch];
            const f32 mapped = hdr / (1.0f + hdr);  // simple Reinhard
            const f32 gamma = std::pow(std::clamp(mapped, 0.0f, 1.0f), 1.0f / 2.2f);
            pixels[i * 4 + ch] = static_cast<u8>(std::clamp(gamma * 255.0f, 0.0f, 255.0f));
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(outputPath.parent_path(), ec);
    return stbi_write_png(outputPath.string().c_str(), static_cast<int>(width), static_cast<int>(height),
                          4, pixels.data(), static_cast<int>(width * 4)) != 0;
}

}  // namespace Luma
