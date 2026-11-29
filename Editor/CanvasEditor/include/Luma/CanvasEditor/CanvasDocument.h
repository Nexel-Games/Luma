#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Luma/UI/CanvasAsset.h"

namespace Luma::CanvasEditor {

class CanvasDocument {
public:
    using Edit = std::function<void(UI::CanvasElementDefinition&)>;

    static CanvasDocument Create(std::string name = "Canvas");
    static std::optional<CanvasDocument> Open(const std::filesystem::path& path,
                                              std::string* error = nullptr);

    const UI::CanvasAsset& Asset() const { return m_asset; }
    const std::filesystem::path& Path() const { return m_path; }
    UI::ElementId Selection() const { return m_selection; }
    void Select(UI::ElementId id);
    bool IsDirty() const { return m_dirty; }
    bool CanUndo() const { return !m_undo.empty(); }
    bool CanRedo() const { return !m_redo.empty(); }
    u64 Revision() const { return m_revision; }

    UI::ElementId AddElement(std::string type, UI::ElementId parent = {},
                             std::string name = {}, Math::Vec2 position = {});
    bool RemoveElement(UI::ElementId id);
    bool Reparent(UI::ElementId id, UI::ElementId parent);
    bool EditElement(UI::ElementId id, const Edit& edit);
    bool EditAsset(const std::function<void(UI::CanvasAsset&)>& edit);
    bool SetAnchors(UI::ElementId id, Math::Vec2 min, Math::Vec2 max,
                    std::optional<Math::Vec2> pivot = {});
    bool Reorder(UI::ElementId id, int direction);
    UI::ElementId Duplicate(UI::ElementId id);
    std::string Copy(UI::ElementId id) const;
    UI::ElementId Paste(std::string_view clipboard, UI::ElementId parent);
    bool Undo();
    bool Redo();
    UI::CanvasValidationResult Validate() const { return m_asset.Validate(); }

    bool Save(std::string* error = nullptr);
    bool SaveAs(const std::filesystem::path& path, std::string* error = nullptr);

private:
    void BeginChange();
    bool Restore(const std::string& snapshot);
    UI::ElementId NextId();

    UI::CanvasAsset m_asset;
    std::filesystem::path m_path;
    UI::ElementId m_selection{};
    bool m_dirty = false;
    u64 m_nextId = 3;
    u64 m_revision = 1;
    std::string m_saved;
    std::vector<std::string> m_undo;
    std::vector<std::string> m_redo;
};

}  // namespace Luma::CanvasEditor
