#include "Luma/UI/CanvasAsset.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#if defined(_WIN32)
#include <Windows.h>
#endif

#include "Luma/Serialization/Json.h"

namespace Luma::UI {
namespace {

SerialValue WriteId(ElementId id) {
    SerialValue value = SerialValue::MakeArray();
    value.PushBack(std::to_string(id.high));
    value.PushBack(std::to_string(id.low));
    return value;
}

bool ReadId(const SerialValue* value, ElementId& id) {
    if (!value || !value->IsArray() || value->Size() != 2 ||
        !value->At(0).IsString() || !value->At(1).IsString()) return false;
    try {
        usize consumedHigh = 0, consumedLow = 0;
        const std::string high = value->At(0).AsString();
        const std::string low = value->At(1).AsString();
        id.high = std::stoull(high, &consumedHigh);
        id.low = std::stoull(low, &consumedLow);
        return consumedHigh == high.size() && consumedLow == low.size();
    } catch (...) {
        id = {};
        return false;
    }
}

SerialValue WriteVec2(Math::Vec2 value) {
    SerialValue out = SerialValue::MakeArray();
    out.PushBack(static_cast<f64>(value.x));
    out.PushBack(static_cast<f64>(value.y));
    return out;
}

SerialValue WriteInsets(Insets value) {
    SerialValue out = SerialValue::MakeArray();
    out.PushBack(static_cast<f64>(value.left));
    out.PushBack(static_cast<f64>(value.top));
    out.PushBack(static_cast<f64>(value.right));
    out.PushBack(static_cast<f64>(value.bottom));
    return out;
}

bool ReadInsets(const SerialValue* value, Insets& out) {
    if (!value || !value->IsArray() || value->Size() < 4) return false;
    out = {static_cast<f32>(value->At(0).AsFloat()),
           static_cast<f32>(value->At(1).AsFloat()),
           static_cast<f32>(value->At(2).AsFloat()),
           static_cast<f32>(value->At(3).AsFloat())};
    return true;
}

SerialValue WriteColor(Color value) {
    SerialValue out = SerialValue::MakeArray();
    out.PushBack(static_cast<i64>(value.r));
    out.PushBack(static_cast<i64>(value.g));
    out.PushBack(static_cast<i64>(value.b));
    out.PushBack(static_cast<i64>(value.a));
    return out;
}

bool ReadColor(const SerialValue* value, Color& out) {
    if (!value || !value->IsArray() || value->Size() < 4) return false;
    auto channel = [&](usize index) {
        return static_cast<u8>(std::clamp<i64>(value->At(index).AsInt(), 0, 255));
    };
    out = {channel(0), channel(1), channel(2), channel(3)};
    return true;
}

SerialValue WriteRect(Rect value) {
    SerialValue out = SerialValue::MakeArray();
    out.PushBack(static_cast<f64>(value.x));
    out.PushBack(static_cast<f64>(value.y));
    out.PushBack(static_cast<f64>(value.width));
    out.PushBack(static_cast<f64>(value.height));
    return out;
}

bool ReadRect(const SerialValue* value, Rect& out) {
    if (!value || !value->IsArray() || value->Size() < 4) return false;
    out = {static_cast<f32>(value->At(0).AsFloat()),
           static_cast<f32>(value->At(1).AsFloat()),
           static_cast<f32>(value->At(2).AsFloat()),
           static_cast<f32>(value->At(3).AsFloat())};
    return true;
}

bool ReadVec2(const SerialValue* value, Math::Vec2& out) {
    if (!value || !value->IsArray() || value->Size() < 2) return false;
    out = {static_cast<f32>(value->At(0).AsFloat()),
           static_cast<f32>(value->At(1).AsFloat())};
    return true;
}

SerialValue WriteElement(const CanvasElementDefinition& element) {
    SerialValue out = element.preservedFields.IsObject() ? element.preservedFields
                                                         : SerialValue::MakeObject();
    out["id"] = WriteId(element.id);
    out["parent"] = WriteId(element.parent);
    out["siblingIndex"] = static_cast<i64>(element.siblingIndex);
    out["type"] = element.type;
    out["name"] = element.name;
    out["enabled"] = element.enabled;
    out["visible"] = element.visible;
    SerialValue rect = SerialValue::MakeObject();
    rect["anchorMin"] = WriteVec2(element.rectTransform.anchorMin);
    rect["anchorMax"] = WriteVec2(element.rectTransform.anchorMax);
    rect["pivot"] = WriteVec2(element.rectTransform.pivot);
    rect["offsetMin"] = WriteVec2(element.rectTransform.offsetMin);
    rect["offsetMax"] = WriteVec2(element.rectTransform.offsetMax);
    rect["scale"] = WriteVec2(element.rectTransform.scale);
    rect["rotationDegrees"] = element.rectTransform.rotationDegrees;
    out["rectTransform"] = std::move(rect);
    SerialValue layout = SerialValue::MakeObject();
    layout["type"] = static_cast<i64>(element.layout.type);
    layout["padding"] = WriteInsets(element.layout.padding);
    layout["spacing"] = element.layout.spacing;
    layout["preferredSize"] = WriteVec2(element.layout.preferredSize);
    layout["minimumSize"] = WriteVec2(element.layout.minimumSize);
    layout["maximumSize"] = WriteVec2(element.layout.maximumSize);
    layout["flex"] = element.layout.flex;
    layout["gridColumns"] = static_cast<i64>(element.layout.gridColumns);
    layout["aspectRatio"] = element.layout.aspectRatio;
    out["layout"] = std::move(layout);
    SerialValue visual = SerialValue::MakeObject();
    visual["type"] = static_cast<i64>(element.visual.type);
    visual["color"] = WriteColor(element.visual.color);
    visual["secondaryColor"] = WriteColor(element.visual.secondaryColor);
    visual["opacity"] = element.visual.opacity;
    visual["textureAsset"] = element.visual.textureAsset;
    visual["uv"] = WriteRect(element.visual.uv);
    visual["clipChildren"] = element.visual.clipChildren;
    visual["progress"] = element.visual.progress;
    visual["fillDirection"] = static_cast<i64>(element.visual.fillDirection);
    visual["shape"] = static_cast<i64>(element.visual.shape);
    out["visual"] = std::move(visual);
    SerialValue text = SerialValue::MakeObject();
    text["content"] = element.text.content;
    text["fontAsset"] = element.text.fontAsset;
    text["fontSize"] = element.text.fontSize;
    text["color"] = WriteColor(element.text.color);
    text["lineSpacing"] = element.text.lineSpacing;
    text["horizontalAlignment"] = static_cast<i64>(element.text.horizontalAlignment);
    text["verticalAlignment"] = static_cast<i64>(element.text.verticalAlignment);
    text["wrap"] = static_cast<i64>(element.text.wrap);
    text["outlineEnabled"] = element.text.outlineEnabled;
    text["outlineColor"] = WriteColor(element.text.outlineColor);
    text["outlineWidth"] = element.text.outlineWidth;
    text["shadowEnabled"] = element.text.shadowEnabled;
    text["shadowColor"] = WriteColor(element.text.shadowColor);
    text["shadowOffset"] = WriteVec2(element.text.shadowOffset);
    text["shadowSoftness"] = element.text.shadowSoftness;
    text["backgroundEnabled"] = element.text.backgroundEnabled;
    text["backgroundColor"] = WriteColor(element.text.backgroundColor);
    text["backgroundPadding"] = WriteInsets(element.text.backgroundPadding);
    out["text"] = std::move(text);
    return out;
}

bool ReadElement(const SerialValue& source, CanvasElementDefinition& element, std::string* error) {
    if (!source.IsObject()) {
        if (error) *error = "Canvas element must be an object";
        return false;
    }
    element.preservedFields = source;
    if (!ReadId(source.Find("id"), element.id)) {
        if (error) *error = "Canvas element has an invalid id";
        return false;
    }
    if (const auto* parent = source.Find("parent"); parent && !ReadId(parent, element.parent)) {
        if (error) *error = "Canvas element has an invalid parent id";
        return false;
    }
    if (const auto* field = source.Find("siblingIndex")) element.siblingIndex = static_cast<u32>(field->AsInt());
    if (const auto* field = source.Find("type")) element.type = field->AsString();
    if (const auto* field = source.Find("name")) element.name = field->AsString();
    if (const auto* field = source.Find("enabled")) element.enabled = field->AsBool(true);
    if (const auto* field = source.Find("visible")) element.visible = field->AsBool(true);
    if (const auto* rect = source.Find("rectTransform"); rect && rect->IsObject()) {
        ReadVec2(rect->Find("anchorMin"), element.rectTransform.anchorMin);
        ReadVec2(rect->Find("anchorMax"), element.rectTransform.anchorMax);
        ReadVec2(rect->Find("pivot"), element.rectTransform.pivot);
        ReadVec2(rect->Find("offsetMin"), element.rectTransform.offsetMin);
        ReadVec2(rect->Find("offsetMax"), element.rectTransform.offsetMax);
        ReadVec2(rect->Find("scale"), element.rectTransform.scale);
        if (const auto* rotation = rect->Find("rotationDegrees"))
            element.rectTransform.rotationDegrees = static_cast<f32>(rotation->AsFloat());
    }
    if (const auto* layout = source.Find("layout"); layout && layout->IsObject()) {
        if (const auto* field = layout->Find("type"))
            element.layout.type = static_cast<LayoutType>(field->AsInt());
        ReadInsets(layout->Find("padding"), element.layout.padding);
        if (const auto* field = layout->Find("spacing"))
            element.layout.spacing = static_cast<f32>(field->AsFloat());
        ReadVec2(layout->Find("preferredSize"), element.layout.preferredSize);
        ReadVec2(layout->Find("minimumSize"), element.layout.minimumSize);
        ReadVec2(layout->Find("maximumSize"), element.layout.maximumSize);
        if (const auto* field = layout->Find("flex"))
            element.layout.flex = static_cast<f32>(field->AsFloat());
        if (const auto* field = layout->Find("gridColumns"))
            element.layout.gridColumns = static_cast<u32>(field->AsInt());
        if (const auto* field = layout->Find("aspectRatio"))
            element.layout.aspectRatio = static_cast<f32>(field->AsFloat());
    }
    if (const auto* visual = source.Find("visual"); visual && visual->IsObject()) {
        if (const auto* field = visual->Find("type"))
            element.visual.type = static_cast<VisualType>(field->AsInt());
        ReadColor(visual->Find("color"), element.visual.color);
        ReadColor(visual->Find("secondaryColor"), element.visual.secondaryColor);
        if (const auto* field = visual->Find("opacity"))
            element.visual.opacity = static_cast<f32>(field->AsFloat());
        if (const auto* field = visual->Find("textureAsset"))
            element.visual.textureAsset = field->AsString();
        ReadRect(visual->Find("uv"), element.visual.uv);
        if (const auto* field = visual->Find("clipChildren"))
            element.visual.clipChildren = field->AsBool();
        if (const auto* field = visual->Find("progress"))
            element.visual.progress = static_cast<f32>(field->AsFloat());
        if (const auto* field = visual->Find("fillDirection"))
            element.visual.fillDirection = static_cast<FillDirection>(field->AsInt());
        if (const auto* field = visual->Find("shape"))
            element.visual.shape = static_cast<ShapeType>(field->AsInt());
    }
    if (const auto* text = source.Find("text"); text && text->IsObject()) {
        if (const auto* field = text->Find("content")) element.text.content = field->AsString();
        if (const auto* field = text->Find("fontAsset")) element.text.fontAsset = field->AsString();
        if (const auto* field = text->Find("fontSize"))
            element.text.fontSize = static_cast<f32>(field->AsFloat());
        ReadColor(text->Find("color"), element.text.color);
        if (const auto* field = text->Find("lineSpacing"))
            element.text.lineSpacing = static_cast<f32>(field->AsFloat());
        if (const auto* field = text->Find("horizontalAlignment"))
            element.text.horizontalAlignment = static_cast<HorizontalTextAlignment>(field->AsInt());
        if (const auto* field = text->Find("verticalAlignment"))
            element.text.verticalAlignment = static_cast<VerticalTextAlignment>(field->AsInt());
        if (const auto* field = text->Find("wrap"))
            element.text.wrap = static_cast<TextWrapMode>(field->AsInt());
        if (const auto* field = text->Find("outlineEnabled"))
            element.text.outlineEnabled = field->AsBool();
        ReadColor(text->Find("outlineColor"), element.text.outlineColor);
        if (const auto* field = text->Find("outlineWidth"))
            element.text.outlineWidth = static_cast<f32>(field->AsFloat());
        if (const auto* field = text->Find("shadowEnabled"))
            element.text.shadowEnabled = field->AsBool();
        ReadColor(text->Find("shadowColor"), element.text.shadowColor);
        ReadVec2(text->Find("shadowOffset"), element.text.shadowOffset);
        if (const auto* field = text->Find("shadowSoftness"))
            element.text.shadowSoftness = static_cast<f32>(field->AsFloat());
        if (const auto* field = text->Find("backgroundEnabled"))
            element.text.backgroundEnabled = field->AsBool();
        ReadColor(text->Find("backgroundColor"), element.text.backgroundColor);
        ReadInsets(text->Find("backgroundPadding"), element.text.backgroundPadding);
    }
    return true;
}

bool ReplaceAtomically(const std::filesystem::path& temporary,
                       const std::filesystem::path& target, std::string* error) {
#if defined(_WIN32)
    if (MoveFileExW(temporary.c_str(), target.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    if (error) *error = "could not atomically replace Canvas Asset (Win32 error " +
                        std::to_string(GetLastError()) + ")";
    return false;
#else
    std::error_code ec;
    std::filesystem::rename(temporary, target, ec);
    if (!ec) return true;
    if (error) *error = "could not atomically replace Canvas Asset: " + ec.message();
    return false;
#endif
}

}  // namespace

std::string CanvasSerializer::SaveToString(const CanvasAsset& asset, bool pretty) {
    SerialValue root = asset.preservedRoot.IsObject() ? asset.preservedRoot
                                                      : SerialValue::MakeObject();
    root["schemaVersion"] = static_cast<i64>(CanvasAsset::kSchemaVersion);
    root["assetId"] = WriteId(asset.assetId);
    root["name"] = asset.name;
    root["referenceResolution"] = WriteVec2(asset.referenceResolution);
    root["rootId"] = WriteId(asset.rootId);
    SerialValue elements = SerialValue::MakeArray();
    for (const auto& element : asset.elements) elements.PushBack(WriteElement(element));
    root["elements"] = std::move(elements);
    SerialValue bindings = SerialValue::MakeArray();
    for (const auto& binding : asset.bindings) {
        SerialValue item = binding.preservedFields.IsObject() ? binding.preservedFields
                                                              : SerialValue::MakeObject();
        item["id"] = WriteId(binding.id);
        item["element"] = WriteId(binding.element);
        item["alias"] = binding.alias;
        item["expectedType"] = binding.expectedType;
        bindings.PushBack(std::move(item));
    }
    root["bindings"] = std::move(bindings);
    SerialValue tracks = SerialValue::MakeArray();
    for (const auto& track : asset.animationTracks) {
        SerialValue item = track.preservedFields.IsObject() ? track.preservedFields : SerialValue::MakeObject();
        item["element"] = WriteId(track.element);
        SerialValue keys = SerialValue::MakeArray();
        for (const auto& key : track.keys) {
            SerialValue value = key.preservedFields.IsObject() ? key.preservedFields : SerialValue::MakeObject();
            value["time"] = key.time;
            value["offset"] = WriteVec2(key.offset);
            value["rotation"] = key.rotation;
            value["opacity"] = key.opacity;
            keys.PushBack(std::move(value));
        }
        item["keys"] = std::move(keys);
        tracks.PushBack(std::move(item));
    }
    root["animationTracks"] = std::move(tracks);
    return WriteJson(root, pretty);
}

bool CanvasSerializer::LoadFromString(CanvasAsset& asset, std::string_view json,
                                      std::string* error) {
    auto parsed = ParseJson(json, error);
    if (!parsed || !parsed->IsObject()) {
        if (parsed && error) *error = "Canvas Asset root must be an object";
        return false;
    }
    CanvasAsset candidate;
    candidate.preservedRoot = *parsed;
    const auto* version = parsed->Find("schemaVersion");
    if (!version || !version->IsInt()) {
        if (error) *error = "Canvas Asset schemaVersion is missing or invalid";
        return false;
    }
    candidate.schemaVersion = static_cast<u32>(version->AsInt());
    if (candidate.schemaVersion != CanvasAsset::kSchemaVersion) {
        if (error) *error = "Unsupported Canvas Asset schema version " +
                            std::to_string(candidate.schemaVersion);
        return false;
    }
    if (!ReadId(parsed->Find("assetId"), candidate.assetId) ||
        !ReadId(parsed->Find("rootId"), candidate.rootId)) {
        if (error) *error = "Canvas Asset has an invalid assetId or rootId";
        return false;
    }
    if (const auto* field = parsed->Find("name")) candidate.name = field->AsString();
    if (!ReadVec2(parsed->Find("referenceResolution"), candidate.referenceResolution)) {
        if (error) *error = "Canvas Asset referenceResolution is missing or invalid";
        return false;
    }
    const auto* elements = parsed->Find("elements");
    if (!elements || !elements->IsArray()) {
        if (error) *error = "Canvas Asset elements array is missing";
        return false;
    }
    for (const auto& source : elements->Elements()) {
        CanvasElementDefinition element;
        if (!ReadElement(source, element, error)) return false;
        candidate.elements.push_back(std::move(element));
    }
    if (const auto* bindings = parsed->Find("bindings"); bindings && bindings->IsArray()) {
        for (const auto& source : bindings->Elements()) {
            if (!source.IsObject()) {
                if (error) *error = "Canvas binding must be an object";
                return false;
            }
            CanvasBindingDefinition binding;
            binding.preservedFields = source;
            if (!ReadId(source.Find("id"), binding.id) ||
                !ReadId(source.Find("element"), binding.element)) {
                if (error) *error = "Canvas binding has an invalid id or element";
                return false;
            }
            if (const auto* field = source.Find("alias")) binding.alias = field->AsString();
            if (const auto* field = source.Find("expectedType")) binding.expectedType = field->AsString();
            candidate.bindings.push_back(std::move(binding));
        }
    }
    if (const auto* tracks = parsed->Find("animationTracks")) {
        if (!tracks->IsArray()) {
            if (error) *error = "Canvas animationTracks must be an array";
            return false;
        }
        for (const auto& item : tracks->Elements()) {
            CanvasAnimationTrack track;
            const auto* keys = item.Find("keys");
            if (!ReadId(item.Find("element"), track.element) || !keys || !keys->IsArray()) {
                if (error) *error = "Canvas animation track requires an element and keys array";
                return false;
            }
            track.preservedFields = item;
            for (const auto& source : keys->Elements()) {
                CanvasKeyframe key;
                const auto* time = source.Find("time");
                const auto* rotation = source.Find("rotation");
                const auto* opacity = source.Find("opacity");
                if (!time || !time->IsNumber() || !rotation || !rotation->IsNumber() ||
                    !opacity || !opacity->IsNumber() || !ReadVec2(source.Find("offset"), key.offset)) {
                    if (error) *error = "Canvas animation key is missing time, offset, rotation, or opacity";
                    return false;
                }
                key.time = static_cast<f32>(time->AsFloat());
                key.rotation = static_cast<f32>(rotation->AsFloat());
                key.opacity = static_cast<f32>(opacity->AsFloat());
                key.preservedFields = source;
                track.keys.push_back(key);
            }
            candidate.animationTracks.push_back(std::move(track));
        }
    }
    CanvasValidationResult validation = candidate.Validate();
    if (!validation.IsValid()) {
        if (error) *error = validation.issues.front().code + ": " + validation.issues.front().message;
        return false;
    }
    asset = std::move(candidate);
    return true;
}

bool CanvasSerializer::SaveToFile(const CanvasAsset& asset,
                                  const std::filesystem::path& path,
                                  std::string* error) {
    const CanvasValidationResult validation = asset.Validate();
    if (!validation.IsValid()) {
        if (error) *error = validation.issues.front().code + ": " + validation.issues.front().message;
        return false;
    }
    std::error_code ec;
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        if (error) *error = "could not create Canvas Asset directory: " + ec.message();
        return false;
    }
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "could not open temporary Canvas Asset for writing";
            return false;
        }
        out << SaveToString(asset);
        out.flush();
        if (!out) {
            if (error) *error = "could not write temporary Canvas Asset";
            out.close();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    if (ReplaceAtomically(temporary, path, error)) return true;
    std::filesystem::remove(temporary, ec);
    return false;
}

bool CanvasSerializer::LoadFromFile(CanvasAsset& asset,
                                    const std::filesystem::path& path,
                                    std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "could not open Canvas Asset for reading";
        return false;
    }
    std::ostringstream stream;
    stream << in.rdbuf();
    return LoadFromString(asset, stream.str(), error);
}

}  // namespace Luma::UI
