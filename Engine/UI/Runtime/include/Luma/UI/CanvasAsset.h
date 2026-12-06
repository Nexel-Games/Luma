#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Luma/Serialization/SerialValue.h"
#include "Luma/UI/UITypes.h"

namespace Luma::UI {

struct CanvasElementDefinition {
    ElementId id{};
    ElementId parent{};
    u32 siblingIndex = 0;
    ElementTypeId type = "Container";
    std::string name = "Element";
    RectTransform rectTransform{};
    LayoutComponent layout{};
    VisualComponent visual{};
    TextComponent text{};
    bool enabled = true;
    bool visible = true;

    // Unknown per-element data is retained across load/save so a newer producer
    // is never silently stripped by an older editor.
    SerialValue preservedFields = SerialValue::MakeObject();
};

struct CanvasBindingDefinition {
    ElementId id{};
    ElementId element{};
    std::string alias;
    ElementTypeId expectedType;
    SerialValue preservedFields = SerialValue::MakeObject();
};

struct CanvasKeyframe {
    f32 time = 0;
    Math::Vec2 offset{};
    f32 rotation = 0;
    f32 opacity = 1;
    SerialValue preservedFields = SerialValue::MakeObject();
};

struct CanvasAnimationTrack {
    ElementId element{};
    std::vector<CanvasKeyframe> keys;
    SerialValue preservedFields = SerialValue::MakeObject();
};

struct CanvasValidationIssue {
    std::string code;
    std::string message;
    ElementId element{};
};

struct CanvasValidationResult {
    std::vector<CanvasValidationIssue> issues;
    bool IsValid() const { return issues.empty(); }
};

class CanvasAsset {
public:
    static constexpr u32 kSchemaVersion = 1;

    u32 schemaVersion = kSchemaVersion;
    ElementId assetId{};
    std::string name = "Canvas";
    Math::Vec2 referenceResolution{1920.0f, 1080.0f};
    ElementId rootId{};
    std::vector<CanvasElementDefinition> elements;
    std::vector<CanvasBindingDefinition> bindings;
    std::vector<CanvasAnimationTrack> animationTracks;

    // Complete source object used to preserve unknown top-level fields.
    SerialValue preservedRoot = SerialValue::MakeObject();

    const CanvasElementDefinition* FindElement(ElementId id) const;
    CanvasElementDefinition* FindElement(ElementId id);
    const CanvasBindingDefinition* FindBinding(ElementId id) const;
    CanvasValidationResult Validate() const;

    static CanvasAsset CreateDefault(std::string name = "Canvas");
};

class CanvasSerializer {
public:
    static std::string SaveToString(const CanvasAsset& asset, bool pretty = true);
    static bool LoadFromString(CanvasAsset& asset, std::string_view json,
                               std::string* error = nullptr);
    static bool SaveToFile(const CanvasAsset& asset, const std::filesystem::path& path,
                           std::string* error = nullptr);
    static bool LoadFromFile(CanvasAsset& asset, const std::filesystem::path& path,
                             std::string* error = nullptr);
};

}  // namespace Luma::UI
