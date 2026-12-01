// LandscapeMaterialGen - writes an auto landscape material (.lmat) from a JSON
// spec, using the same builder as the Landscape panel's Paint tab
// (Material::BuildLandscapeMaterial), then reloads, reads back and compiles
// the result to verify it.
//
//   LandscapeMaterialGen <spec.json> <out.lmat>
//
// Spec (all fields optional except layers; layer 0 is the base):
//   { "name": "M_Landscape", "mappingScale": 8,
//     "layers": [ { "name": "Grass", "tint": [1,1,1], "roughness": 0.9,
//                   "baseColor": "/Game/Landscape/Textures/T_Grass_BaseColor",
//                   "normal": "/Game/Landscape/Textures/T_Grass_Normal",
//                   "height": [min, max, blend], "slope": [min, max, blend] }, ... ] }
//
// When <out.lmat> is inside a project's Assets folder, every texture path is
// checked against the files there (/Game/X -> Assets/X.png|jpg|...).

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "Luma/Material/GraphAssets.h"
#include "Luma/Material/LandscapeMaterial.h"
#include "Luma/MaterialCompiler/Translator.h"
#include "Luma/Serialization/Json.h"

using namespace Luma;
namespace fs = std::filesystem;

namespace {

bool ReadRange(const SerialValue* v, bool& enabled, f32& lo, f32& hi, f32& blend) {
    if (!v) return true;
    if (!v->IsArray() || v->Size() < 2) return false;
    enabled = true;
    lo = static_cast<f32>(v->At(0).AsFloat());
    hi = static_cast<f32>(v->At(1).AsFloat());
    if (v->Size() > 2) blend = static_cast<f32>(v->At(2).AsFloat());
    return true;
}

// The project's Assets folder containing `p`, or empty.
fs::path AssetsRoot(fs::path p) {
    for (p = fs::absolute(p).parent_path(); !p.empty() && p != p.root_path(); p = p.parent_path()) {
        if (p.filename() == "Assets") return p;
    }
    return {};
}

bool TextureExists(const fs::path& assets, const std::string& virtualPath) {
    constexpr std::string_view kGame = "/Game/";
    if (virtualPath.rfind(kGame, 0) != 0) return false;
    const fs::path base = assets / fs::path(virtualPath.substr(kGame.size()));
    for (const char* ext : {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".hdr", ".exr", ".ltex"}) {
        fs::path f = base;
        f += ext;
        if (fs::exists(f)) return true;
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: LandscapeMaterialGen <spec.json> <out.lmat>\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    std::stringstream text;
    text << in.rdbuf();
    std::string err;
    const std::optional<SerialValue> json = ParseJson(text.str(), &err);
    if (!json || !json->IsObject()) {
        std::fprintf(stderr, "spec: %s\n", err.empty() ? "not a JSON object" : err.c_str());
        return 1;
    }

    Material::LandscapeMaterialSpec spec;
    if (const SerialValue* v = json->Find("name")) spec.name = v->AsString(spec.name);
    if (const SerialValue* v = json->Find("mappingScale")) spec.mappingScale = static_cast<f32>(v->AsFloat(4.0));
    const SerialValue* layers = json->Find("layers");
    if (!layers || !layers->IsArray() || layers->Size() == 0 || layers->Size() > 4) {
        std::fprintf(stderr, "spec: \"layers\" must be an array of 1..4 layers\n");
        return 1;
    }
    for (usize i = 0; i < 4; ++i) {
        Material::LandscapeMaterialLayer& L = spec.layers[i];
        L = {};
        L.enabled = i < layers->Size();
        if (!L.enabled) continue;
        const SerialValue& s = layers->At(i);
        if (const SerialValue* v = s.Find("name")) L.name = v->AsString(L.name);
        if (const SerialValue* v = s.Find("tint"); v && v->IsArray() && v->Size() >= 3)
            L.tint = {static_cast<f32>(v->At(0).AsFloat()), static_cast<f32>(v->At(1).AsFloat()),
                      static_cast<f32>(v->At(2).AsFloat())};
        if (const SerialValue* v = s.Find("roughness")) L.roughness = static_cast<f32>(v->AsFloat(L.roughness));
        if (const SerialValue* v = s.Find("baseColor")) L.baseColorTexture = v->AsString();
        if (const SerialValue* v = s.Find("normal")) L.normalTexture = v->AsString();
        if (!ReadRange(s.Find("height"), L.heightRule, L.heightMin, L.heightMax, L.heightBlend) ||
            !ReadRange(s.Find("slope"), L.slopeRule, L.slopeMin, L.slopeMax, L.slopeBlend)) {
            std::fprintf(stderr, "spec: layer %zu: height/slope must be [min, max, blend]\n", i);
            return 1;
        }
        if (i > 0 && !L.heightRule && !L.slopeRule)
            std::fprintf(stderr, "warning: layer %zu (%s) has no rule and never shows\n", i, L.name.c_str());
    }

    const fs::path out = argv[2];
    if (const fs::path assets = AssetsRoot(out); !assets.empty()) {
        bool missing = false;
        for (const auto& L : spec.layers) {
            if (!L.enabled) continue;
            for (const std::string* t : {&L.baseColorTexture, &L.normalTexture}) {
                if (!t->empty() && !TextureExists(assets, *t)) {
                    std::fprintf(stderr, "missing texture: %s (under %s)\n", t->c_str(), assets.string().c_str());
                    missing = true;
                }
            }
        }
        if (missing) return 1;
    }

    const Material::GraphMaterial built = Material::BuildLandscapeMaterial(spec);
    if (!Material::GraphAssetSerializer::Save(built, out, &err)) {
        std::fprintf(stderr, "save failed: %s\n", err.c_str());
        return 1;
    }

    // Verify what was written: it loads, reads back as an auto landscape
    // material with the same layers, and compiles.
    Material::GraphMaterial loaded;
    if (!Material::GraphAssetSerializer::Load(loaded, out, &err)) {
        std::fprintf(stderr, "reload failed: %s\n", err.c_str());
        return 1;
    }
    const auto readBack = Material::ReadLandscapeMaterialSpec(loaded);
    if (!readBack) {
        std::fprintf(stderr, "written material does not read back as a landscape material\n");
        return 1;
    }
    for (usize i = 0; i < 4; ++i) {
        const auto& a = spec.layers[i];
        const auto& b = readBack->layers[i];
        if (a.enabled != b.enabled || (a.enabled && (a.name != b.name || a.baseColorTexture != b.baseColorTexture ||
                                                     a.normalTexture != b.normalTexture))) {
            std::fprintf(stderr, "layer %zu does not round-trip\n", i);
            return 1;
        }
    }
    const MaterialCompiler::CompiledMaterial compiled = MaterialCompiler::Translator(loaded, nullptr, {}).Finish();
    if (!compiled.Ok()) {
        for (const auto& e : compiled.errors) std::fprintf(stderr, "compile error: %s\n", e.message.c_str());
        return 1;
    }

    std::printf("wrote %s\n", out.string().c_str());
    for (usize i = 0; i < 4; ++i) {
        const auto& L = readBack->layers[i];
        if (!L.enabled) continue;
        std::printf("  layer %zu %-12s color=%s normal=%s", i, L.name.c_str(),
                    L.baseColorTexture.empty() ? "(tint)" : L.baseColorTexture.c_str(),
                    L.normalTexture.empty() ? "(flat)" : L.normalTexture.c_str());
        if (L.heightRule) std::printf(" height[%g..%g]", L.heightMin, L.heightMax);
        if (L.slopeRule) std::printf(" slope[%g..%g]", L.slopeMin, L.slopeMax);
        std::printf("\n");
    }
    std::printf("compiled OK (%zu nodes)\n", loaded.graph.Nodes().size());
    return 0;
}
