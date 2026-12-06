#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Components/LumeXComponents.h"

// Loading the LumeX system a component plays (Niagara: UNiagaraComponent::Asset).
//
// Components store asset references the way the asset picker and drag-drop
// write them: virtual paths ("/Game/VFX/FX_Fire.lumex" or "/Game/VFX/FX_Fire").
// The LumeX module cannot resolve those itself (it does not know the project's
// asset roots), so the host (editor or game runtime) installs a resolver once
// the roots are known. Plain file paths still load without one.

namespace Luma::LumeX {

using LumeXAssetResolver =
    std::function<std::optional<std::filesystem::path>(std::string_view reference)>;

// Installs (or, with an empty function, removes) the host's resolver.
void SetLumeXAssetResolver(LumeXAssetResolver resolver);

// The .lumex file `reference` names: through the host resolver first, then as
// a plain file path. nullopt when it names no existing file.
std::optional<std::filesystem::path> ResolveLumeXAssetFile(std::string_view reference);

bool LoadLumeXSystemAssetFile(const std::filesystem::path& file, LumeXSystemAsset& out);

// What a component plays: its system asset when it resolves and parses,
// otherwise its template preset. `outFile` receives the asset file when one
// was loaded (empty for presets) so callers can watch it for changes.
LumeXSystemAsset LoadLumeXComponentSystem(const LumeXComponent& comp,
                                          std::filesystem::path* outFile = nullptr);

}  // namespace Luma::LumeX
