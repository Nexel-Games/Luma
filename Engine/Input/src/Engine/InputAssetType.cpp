#include "Luma/Input/Engine/InputAssetType.h"

namespace Luma::Input {

RegistrationToken RegisterInputAssetType(
    AssetTypeRegistry& registry,
    std::function<void(const std::filesystem::path&)> openHook) {
    AssetTypeDesc desc;
    desc.id = kInputAssetTypeId;              // "input-actions"
    desc.displayName = "Input Actions";
    desc.icon = "Input";                       // game-controller glyph for input actions
    desc.owner = "Engine";
    desc.extensions = {"linput"};
    desc.builtin = AssetType::Unknown;         // registered type, not in the core enum
    desc.nativeExtension = kInputAssetExtension;  // ".linput"
    desc.importSection = "Input";
    desc.importFolder = "Input";
    desc.dragType = "asset/file";

    if (openHook) {
        desc.open = [openHook = std::move(openHook)](
                        const std::filesystem::path& path, const AssetOpenContext&) {
            openHook(path);
        };
    }
    return registry.Register(std::move(desc));
}

bool CreateInputAssetFile(const std::filesystem::path& path, InputTemplate tmpl,
                          std::string* error) {
    const std::string name = path.stem().string();
    InputActionAsset asset = BuildTemplate(tmpl, name.empty() ? "Input" : name);
    return SaveToFile(asset, path, error);
}

}  // namespace Luma::Input
