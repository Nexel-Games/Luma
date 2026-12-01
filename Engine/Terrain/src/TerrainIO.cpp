#include "Luma/Terrain/TerrainIO.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>

#include "Luma/Core/Log.h"

namespace Luma::Terrain::TerrainIO {
namespace {

struct FileHeader {
    char magic[4];
    u32 version;
    u32 flags;
    u32 reserved;
};
static_assert(sizeof(FileHeader) == 16);

constexpr u32 kVersion = 1;
constexpr u32 kMaxLayers = 64;
// Guards a corrupt file from requesting a huge allocation. 16385^2 verts covers
// a 256-component landscape at 63 quads — far beyond any realistic terrain.
constexpr u64 kMaxVerts = 16385ull * 16385ull;

template <typename T>
void WritePod(std::ofstream& f, const T& v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(T));
}
template <typename T>
bool ReadPod(std::ifstream& f, T& v) {
    f.read(reinterpret_cast<char*>(&v), sizeof(T));
    return static_cast<bool>(f);
}

void WriteString(std::ofstream& f, const std::string& s) {
    const u32 n = static_cast<u32>(std::min<usize>(s.size(), std::numeric_limits<u32>::max()));
    WritePod(f, n);
    if (n > 0) f.write(s.data(), n);
}
bool ReadString(std::ifstream& f, std::string& s) {
    u32 n = 0;
    if (!ReadPod(f, n) || n > 1'048'576u) return false;
    s.resize(n);
    if (n > 0) f.read(s.data(), n);
    return static_cast<bool>(f);
}

void WriteAutoRule(std::ofstream& f, const LayerAutoRule& r) {
    WritePod(f, static_cast<u8>(r.heightEnabled));
    WritePod(f, r.minHeight);
    WritePod(f, r.maxHeight);
    WritePod(f, r.heightBlend);
    WritePod(f, static_cast<u8>(r.slopeEnabled));
    WritePod(f, r.minSlopeDeg);
    WritePod(f, r.maxSlopeDeg);
    WritePod(f, r.slopeBlendDeg);
}
bool ReadAutoRule(std::ifstream& f, LayerAutoRule& r) {
    u8 he = 0, se = 0;
    if (!ReadPod(f, he) || !ReadPod(f, r.minHeight) || !ReadPod(f, r.maxHeight) ||
        !ReadPod(f, r.heightBlend) || !ReadPod(f, se) || !ReadPod(f, r.minSlopeDeg) ||
        !ReadPod(f, r.maxSlopeDeg) || !ReadPod(f, r.slopeBlendDeg))
        return false;
    r.heightEnabled = he != 0;
    r.slopeEnabled = se != 0;
    return true;
}

}  // namespace

bool Write(const std::filesystem::path& outputPath, const TerrainData& terrain) {
    if (!terrain.Valid()) {
        LUMA_LOG_ERROR("TerrainIO", "Refusing to write invalid terrain to '{}'", outputPath.string());
        return false;
    }
    std::ofstream f(outputPath, std::ios::binary);
    if (!f.is_open()) {
        LUMA_LOG_ERROR("TerrainIO", "Cannot open '{}' for writing", outputPath.string());
        return false;
    }
    const FileHeader header{{'L', 'T', 'R', 'N'}, kVersion, 0, 0};
    f.write(reinterpret_cast<const char*>(&header), sizeof(header));

    const TerrainConfig& c = terrain.Config();
    WritePod(f, c.sectionSizeQuads);
    WritePod(f, c.numComponentsX);
    WritePod(f, c.numComponentsY);
    WritePod(f, c.quadSize);
    WritePod(f, c.heightScale);

    const u32 layerCount = static_cast<u32>(terrain.LayerCount());
    WritePod(f, layerCount);
    for (const TerrainLayer& l : terrain.Layers()) {
        WriteString(f, l.name);
        WriteString(f, l.material);
        WritePod(f, l.uvScale);
        WritePod(f, l.baseWeight);
        WritePod(f, static_cast<u8>(l.visible));
        WriteAutoRule(f, l.autoRule);
    }

    const std::vector<u16>& heights = terrain.Heights();
    const u32 vertCount = static_cast<u32>(heights.size());
    WritePod(f, vertCount);
    f.write(reinterpret_cast<const char*>(heights.data()),
            static_cast<std::streamsize>(heights.size() * sizeof(u16)));
    for (const std::vector<u8>& w : terrain.Weights())
        f.write(reinterpret_cast<const char*>(w.data()),
                static_cast<std::streamsize>(w.size()));

    if (!f.good()) {
        LUMA_LOG_ERROR("TerrainIO", "Write failed for '{}'", outputPath.string());
        return false;
    }
    LUMA_LOG_INFO("TerrainIO", "Wrote terrain '{}' ({}x{} verts, {} layers)", outputPath.string(),
                  c.VertsX(), c.VertsY(), layerCount);
    return true;
}

std::optional<TerrainData> Read(const std::filesystem::path& inputPath, std::string* error) {
    const auto fail = [&](const char* msg) -> std::optional<TerrainData> {
        if (error) *error = msg;
        LUMA_LOG_ERROR("TerrainIO", "Read '{}' failed: {}", inputPath.string(), msg);
        return std::nullopt;
    };
    if (error) error->clear();

    std::ifstream f(inputPath, std::ios::binary);
    if (!f.is_open()) return fail("could not open file");

    FileHeader header{};
    f.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!f || std::memcmp(header.magic, "LTRN", 4) != 0 || header.version != kVersion)
        return fail("bad header or version");

    TerrainConfig c;
    if (!ReadPod(f, c.sectionSizeQuads) || !ReadPod(f, c.numComponentsX) ||
        !ReadPod(f, c.numComponentsY) || !ReadPod(f, c.quadSize) || !ReadPod(f, c.heightScale))
        return fail("truncated config");
    if (c.sectionSizeQuads == 0 || c.numComponentsX == 0 || c.numComponentsY == 0)
        return fail("degenerate config");
    const u64 expectVerts = static_cast<u64>(c.VertsX()) * c.VertsY();
    if (expectVerts == 0 || expectVerts > kMaxVerts) return fail("implausible vertex count");

    u32 layerCount = 0;
    if (!ReadPod(f, layerCount) || layerCount == 0 || layerCount > kMaxLayers)
        return fail("bad layer count");
    std::vector<TerrainLayer> layers(layerCount);
    for (TerrainLayer& l : layers) {
        u8 visible = 1;
        if (!ReadString(f, l.name) || !ReadString(f, l.material) || !ReadPod(f, l.uvScale) ||
            !ReadPod(f, l.baseWeight) || !ReadPod(f, visible) || !ReadAutoRule(f, l.autoRule))
            return fail("truncated layer");
        l.visible = visible != 0;
    }

    u32 vertCount = 0;
    if (!ReadPod(f, vertCount) || vertCount != expectVerts) return fail("vertex count mismatch");
    std::vector<u16> heights(vertCount);
    f.read(reinterpret_cast<char*>(heights.data()),
           static_cast<std::streamsize>(heights.size() * sizeof(u16)));
    if (!f) return fail("truncated heightmap");

    std::vector<std::vector<u8>> weights(layerCount);
    for (std::vector<u8>& w : weights) {
        w.resize(vertCount);
        f.read(reinterpret_cast<char*>(w.data()), static_cast<std::streamsize>(w.size()));
        if (!f) return fail("truncated weightmap");
    }

    TerrainData terrain;
    if (!terrain.Adopt(c, std::move(heights), std::move(layers), std::move(weights)))
        return fail("inconsistent buffers");
    return terrain;
}

namespace {
constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int B64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
}  // namespace

std::string EncodeHeights(const std::vector<u16>& heights) {
    const usize bytes = heights.size() * 2;
    std::string out;
    out.reserve((bytes + 2) / 3 * 4);
    auto byteAt = [&](usize i) -> u32 {
        const u16 h = heights[i / 2];
        return (i & 1) ? static_cast<u32>(h >> 8) : static_cast<u32>(h & 0xFF);
    };
    for (usize i = 0; i < bytes; i += 3) {
        const usize n = std::min<usize>(3, bytes - i);
        const u32 v = (byteAt(i) << 16) | (n > 1 ? byteAt(i + 1) << 8 : 0u) | (n > 2 ? byteAt(i + 2) : 0u);
        out.push_back(kB64[(v >> 18) & 63]);
        out.push_back(kB64[(v >> 12) & 63]);
        out.push_back(n > 1 ? kB64[(v >> 6) & 63] : '=');
        out.push_back(n > 2 ? kB64[v & 63] : '=');
    }
    return out;
}

std::optional<std::vector<u16>> DecodeHeights(std::string_view text, usize expectedCount) {
    if (text.size() % 4 != 0) return std::nullopt;
    std::vector<u8> bytes;
    bytes.reserve(text.size() / 4 * 3);
    for (usize i = 0; i < text.size(); i += 4) {
        int v[4];
        int pad = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = text[i + static_cast<usize>(k)];
            if (c == '=') {
                // Padding only in the last group's final two characters.
                if (i + 4 != text.size() || k < 2) return std::nullopt;
                v[k] = 0;
                ++pad;
                continue;
            }
            if (pad) return std::nullopt;
            v[k] = B64Value(c);
            if (v[k] < 0) return std::nullopt;
        }
        const u32 word = (static_cast<u32>(v[0]) << 18) | (static_cast<u32>(v[1]) << 12) |
                         (static_cast<u32>(v[2]) << 6) | static_cast<u32>(v[3]);
        bytes.push_back(static_cast<u8>(word >> 16));
        if (pad < 2) bytes.push_back(static_cast<u8>((word >> 8) & 0xFF));
        if (pad < 1) bytes.push_back(static_cast<u8>(word & 0xFF));
    }
    if (bytes.size() != expectedCount * 2) return std::nullopt;
    std::vector<u16> heights(expectedCount);
    for (usize i = 0; i < expectedCount; ++i) {
        heights[i] = static_cast<u16>(bytes[i * 2] | (bytes[i * 2 + 1] << 8));
    }
    return heights;
}

}  // namespace Luma::Terrain::TerrainIO
