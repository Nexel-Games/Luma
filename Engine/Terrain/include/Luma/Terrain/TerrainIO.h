#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "Luma/Terrain/TerrainData.h"

// Binary serialization for terrain assets (.lterrain). Heightmaps and weightmaps
// are large, so they are stored as raw u16/u8 blobs rather than inline in the
// scene JSON. Format mirrors the engine's other binary assets (magic+version
// header, length-prefixed strings, bulk arrays).

namespace Luma::Terrain::TerrainIO {

bool Write(const std::filesystem::path& outputPath, const TerrainData& terrain);

std::optional<TerrainData> Read(const std::filesystem::path& inputPath,
                                std::string* error = nullptr);

// Compact text form of a raw heightmap for embedding in a level (scene JSON):
// little-endian u16 samples, base64 (RFC 4648, padded). About a third of the
// size of a JSON float array and lossless for u16 heights.
std::string EncodeHeights(const std::vector<u16>& heights);
// Decodes EncodeHeights output; nullopt on malformed text or when the sample
// count is not `expectedCount`.
std::optional<std::vector<u16>> DecodeHeights(std::string_view text, usize expectedCount);

}  // namespace Luma::Terrain::TerrainIO
