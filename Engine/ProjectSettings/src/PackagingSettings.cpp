#include "Luma/Settings/PackagingSettings.h"

#include <algorithm>

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

const std::vector<std::string>& PackagingConfigNames() {
    static const std::vector<std::string> names = {"Debug", "Development", "Release", "Shipping"};
    return names;
}

void Sanitize(PackagingSettings& s) {
    if (s.outputDir.size() > 1024) s.outputDir.resize(1024);
    if (s.configName.empty()) s.configName = "Development";
    if (s.configName.size() > 64) s.configName.resize(64);
    std::vector<std::string> unique;
    for (std::string& scene : s.includedScenes) {
        if (scene.empty()) continue;
        if (scene.size() > 1024) scene.resize(1024);
        if (std::find(unique.begin(), unique.end(), scene) == unique.end()) unique.push_back(scene);
    }
    s.includedScenes = std::move(unique);
}

SerialValue SavePackaging(const PackagingSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["outputDir"] = s.outputDir;
    out["configName"] = s.configName;
    out["cookAllScenes"] = s.cookAllScenes;
    SerialValue scenes = SerialValue::MakeArray();
    for (const std::string& scene : s.includedScenes) scenes.PushBack(scene);
    out["includedScenes"] = std::move(scenes);
    return out;
}

PackagingSettings LoadPackaging(const SerialValue& section) {
    PackagingSettings s;
    s.outputDir = ReadString(section, "outputDir", s.outputDir);
    s.configName = ReadString(section, "configName", s.configName);
    s.cookAllScenes = ReadBool(section, "cookAllScenes", s.cookAllScenes);
    if (const SerialValue* arr = section.IsObject() ? section.Find("includedScenes") : nullptr;
        arr && arr->IsArray()) {
        s.includedScenes.clear();
        for (const SerialValue& v : arr->Elements()) {
            std::string scene = v.AsString();
            if (!scene.empty()) s.includedScenes.push_back(std::move(scene));
        }
    }
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
