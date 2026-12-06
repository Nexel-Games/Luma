#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Luma/Core/Registration.h"
#include "Luma/Editor/SettingsPageRegistry.h"
#include "Luma/Settings/AudioSettings.h"
#include "Luma/Settings/GeneralSettings.h"
#include "Luma/Settings/InputSettings.h"
#include "Luma/Settings/LayerSettings.h"
#include "Luma/Settings/NavigationSettings.h"
#include "Luma/Settings/PackagingSettings.h"
#include "Luma/Settings/PhysicsSettings.h"
#include "Luma/Settings/TimeSettings.h"
#include "Luma/Slate/Context.h"

// Project Settings pages that edit the Luma::Settings data models. Each page
// edits its settings object in place and persists one section of a Config file
// (see the page id / config file constants in the matching Luma::Settings
// header). The Draw* bodies are exposed so tests can drive a page without the
// whole window.

namespace Luma::Editor::Panels {

using Slate::Rect;

// --- Scalar pages (RowLayout of label/control rows) ---------------------------

// `projectName` (optional) supplies the placeholder/fallback display name.
RegistrationToken RegisterGeneralPage(SettingsPageRegistry& pages, Settings::GeneralSettings& settings,
                                      std::function<std::string()> projectName = {},
                                      std::function<std::string()> engineVersion = {});
RegistrationToken RegisterPhysicsPage(SettingsPageRegistry& pages, Settings::PhysicsSettings& settings);
RegistrationToken RegisterTimePage(SettingsPageRegistry& pages, Settings::TimeSettings& settings);
RegistrationToken RegisterNavigationPage(SettingsPageRegistry& pages, Settings::NavigationSettings& settings);

bool DrawGeneralPage(Slate::Context& ui, const Rect& area, Settings::GeneralSettings& s,
                     const std::string& projectName, const std::string& engineVersion);
bool DrawPhysicsPage(Slate::Context& ui, const Rect& area, Settings::PhysicsSettings& s);
bool DrawTimePage(Slate::Context& ui, const Rect& area, Settings::TimeSettings& s);
bool DrawNavigationPage(Slate::Context& ui, const Rect& area, Settings::NavigationSettings& s);

// --- List pages (variable-length rows: buses, tags/layers, bindings) ----------

RegistrationToken RegisterAudioPage(SettingsPageRegistry& pages, Settings::AudioSettings& settings);
RegistrationToken RegisterTagsAndLayersPage(SettingsPageRegistry& pages, Settings::LayerSettings& settings);
RegistrationToken RegisterInputPage(SettingsPageRegistry& pages, Settings::InputSettings& settings);
// `listScenes` (optional) returns project-relative scene paths offered when
// choosing which scenes to include.
RegistrationToken RegisterPackagingPage(SettingsPageRegistry& pages, Settings::PackagingSettings& settings,
                                        std::function<std::vector<std::string>()> listScenes = {});

// The list pages have a variable number of rows; `outHeight` (optional) reports
// the laid-out content height so the window can size its scrollbar.
bool DrawAudioPage(Slate::Context& ui, const Rect& area, Settings::AudioSettings& s, f32* outHeight = nullptr);
bool DrawTagsAndLayersPage(Slate::Context& ui, const Rect& area, Settings::LayerSettings& s,
                           f32* outHeight = nullptr);
bool DrawInputPage(Slate::Context& ui, const Rect& area, Settings::InputSettings& s, f32* outHeight = nullptr);
bool DrawPackagingPage(Slate::Context& ui, const Rect& area, Settings::PackagingSettings& s,
                       const std::vector<std::string>& availableScenes, f32* outHeight = nullptr);

}  // namespace Luma::Editor::Panels
