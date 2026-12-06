#include "Luma/LumeX/Assets/LumeXAssetLoader.h"

#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

#include "Luma/Core/Log.h"
#include "Luma/Serialization/Json.h"

namespace Luma::LumeX {

namespace {
std::mutex& ResolverMutex() {
    static std::mutex m;
    return m;
}
LumeXAssetResolver& Resolver() {
    static LumeXAssetResolver resolver;
    return resolver;
}
}  // namespace

void SetLumeXAssetResolver(LumeXAssetResolver resolver) {
    std::lock_guard lock(ResolverMutex());
    Resolver() = std::move(resolver);
}

std::optional<std::filesystem::path> ResolveLumeXAssetFile(std::string_view reference) {
    if (reference.empty()) return std::nullopt;
    LumeXAssetResolver resolver;
    {
        std::lock_guard lock(ResolverMutex());
        resolver = Resolver();
    }
    if (resolver) {
        if (auto file = resolver(reference)) return file;
    }
    std::error_code ec;
    const std::filesystem::path direct{std::string(reference)};
    if (std::filesystem::is_regular_file(direct, ec)) return direct;
    return std::nullopt;
}

bool LoadLumeXSystemAssetFile(const std::filesystem::path& file, LumeXSystemAsset& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string err;
    auto parsed = ParseJson(ss.str(), &err);
    if (!parsed) {
        LUMA_LOG_WARN("LumeX", "Failed to parse '{}': {}", file.string(), err);
        return false;
    }
    LumeXSystemAsset asset;
    if (!LumeXSystemAsset::Deserialize(*parsed, asset)) {
        LUMA_LOG_WARN("LumeX", "'{}' is not a valid LumeX system", file.string());
        return false;
    }
    out = std::move(asset);
    return true;
}

LumeXSystemAsset LoadLumeXComponentSystem(const LumeXComponent& comp, std::filesystem::path* outFile) {
    if (outFile) outFile->clear();
    if (auto file = ResolveLumeXAssetFile(comp.systemAsset)) {
        LumeXSystemAsset asset;
        if (LoadLumeXSystemAssetFile(*file, asset)) {
            if (outFile) *outFile = *file;
            return asset;
        }
    }
    return LumeXSystemAsset::MakeTemplate(comp.templatePreset.empty()
                                              ? std::string_view{"FX_Fire"}
                                              : std::string_view{comp.templatePreset});
}

}  // namespace Luma::LumeX
