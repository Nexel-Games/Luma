#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

#include "Luma/Core/Event.h"
#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Input/Devices/DeviceManager.h"
#include "Luma/Input/Events/InputEventQueue.h"
#include "Luma/Input/Platform/PlatformInputBridge.h"
#include "Luma/Input/Rebinding/RebindingOperation.h"
#include "Luma/Slate/Context.h"

namespace Luma::Input {
class InputInstance;
}

namespace Luma::InputEditor {

class InputMappingEditor {
public:
    using EditHandler =
        std::function<void(std::string, Input::InputActionAsset, Input::InputActionAsset)>;

    static std::unique_ptr<InputMappingEditor> Open(const std::filesystem::path& file,
                                                     std::string* error = nullptr);
    ~InputMappingEditor();

    const std::filesystem::path& AssetPath() const noexcept { return m_file; }
    const std::shared_ptr<Input::InputActionAsset>& AssetHandle() const noexcept { return m_asset; }
    std::string Title() const;
    bool IsDirty() const;
    bool Save(std::string* error = nullptr);
    void SetEditHandler(EditHandler handler) { m_onEdit = std::move(handler); }
    void SetHistoryActions(std::function<void()> undo, std::function<void()> redo) {
        m_undo = std::move(undo);
        m_redo = std::move(redo);
    }
    void SetIcons(TextureHandle actionMap, TextureHandle action, TextureHandle binding,
                  TextureHandle composite) {
        m_actionMapIcon = actionMap;
        m_actionIcon = action;
        m_bindingIcon = binding;
        m_compositeIcon = composite;
    }
    void SetToolbarIcons(TextureHandle save, TextureHandle undo, TextureHandle redo) {
        m_saveIcon = save;
        m_undoIcon = undo;
        m_redoIcon = redo;
    }
    void SetIcon(std::string name, TextureHandle texture) { m_icons[std::move(name)] = texture; }
    void OnInputEvent(Luma::Event& event);
    void Draw(Slate::Context& ui, const Slate::Rect& area);

private:
    InputMappingEditor(std::filesystem::path file, Input::InputActionAsset asset);
    void DrawMaps(Slate::Context& ui, const Slate::Rect& area);
    void DrawActions(Slate::Context& ui, const Slate::Rect& area);
    void DrawProperties(Slate::Context& ui, const Slate::Rect& area);
    void DrawDebugger(Slate::Context& ui, const Slate::Rect& area);
    void EnsureRuntime();
    void StartListening();
    void ApplyEdit(std::string label, Input::InputActionAsset before);

    std::filesystem::path m_file;
    std::shared_ptr<Input::InputActionAsset> m_asset;
    std::string m_savedJson;
    EditHandler m_onEdit;
    std::function<void()> m_undo;
    std::function<void()> m_redo;
    std::string m_statusMessage;

    Input::DeviceManager m_devices;
    Input::InputEventQueue m_eventQueue;
    Input::PlatformInputBridge m_bridge;
    std::unique_ptr<Input::InputInstance> m_runtime;
    std::unique_ptr<Input::RebindingOperation> m_rebinding;
    std::string m_runtimeJson;
    Input::Guid m_runtimeMap;
    std::vector<Input::InputEvent> m_recentEvents;
    Input::Guid m_selectedMap;
    Input::Guid m_selectedAction;
    Input::Guid m_selectedBinding;
    Input::Guid m_selectedScheme;
    std::string m_mapSearch;
    std::string m_actionSearch;
    std::string m_mapName;
    std::string m_actionName;
    std::string m_bindingPath;
    std::string m_bindingLabel;
    std::string m_bindingGroups;
    std::string m_controlSearch;
    std::string m_schemeName;
    std::string m_schemeGroup;
    Input::Guid m_nameMapId;
    Input::Guid m_nameActionId;
    Input::Guid m_nameSchemeId;
    std::string m_actionInteractionType;
    std::string m_actionProcessorType;
    std::string m_bindingInteractionType;
    std::string m_bindingProcessorType;
    std::string m_bindingFilterGroup;
    int m_deviceFilter = 0;
    int m_schemeDeviceFilter = 0;
    int m_debugDevice = 0;
    std::string m_debugControlSearch;
    std::vector<Input::Guid> m_collapsedActions;
    std::vector<Input::InputBinding> m_bindingClipboard;
    int m_selectedInteraction = -1;
    int m_selectedProcessor = -1;
    int m_selectedBindingInteraction = -1;
    int m_selectedBindingProcessor = -1;
    Input::Guid m_dragAction;
    Input::Guid m_dragBinding;
    Input::Guid m_dragMap;
    bool m_schemeMode = false;
    bool m_debuggerOpen = false;
    bool m_liveTesting = false;
    f32 m_leftRatio = 0.20f;
    f32 m_rightRatio = 0.67f;
    f32 m_mainRatio = 0.72f;
    f32 m_mapScroll = 0.0f;
    f32 m_schemeScroll = 0.0f;
    f32 m_actionScroll = 0.0f;
    TextureHandle m_actionMapIcon = 0;
    TextureHandle m_actionIcon = 0;
    TextureHandle m_bindingIcon = 0;
    TextureHandle m_compositeIcon = 0;
    TextureHandle m_saveIcon = 0;
    TextureHandle m_undoIcon = 0;
    TextureHandle m_redoIcon = 0;
    std::unordered_map<std::string, TextureHandle> m_icons;
};

}  // namespace Luma::InputEditor
