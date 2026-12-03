#include "RecastVariant.h"

#include <cmath>
#include <set>
#include <tuple>
#include <utility>

#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Serialization/Json.h"

namespace Luma::Editor {
namespace {

constexpr usize kMaxBytes = 1024 * 1024;
constexpr usize kMaxEdits = 4096;
constexpr i64 kVersion = 1;

// Replay v1 deliberately supports known engine components only. A future
// registry may declare a typed, replay-safe edit adapter for other components.
bool Supported(std::string_view component) {
    return component == "Transform" || component == "Light" || component == "Camera";
}

bool ValuesMatch(const SerialValue& a, const SerialValue& b) {
    // JSON writes integral floats without a decimal point. Compare by their
    // canonical JSON spelling rather than converting large integers to doubles.
    return WriteJson(a, false) == WriteJson(b, false);
}

bool SupportedShape(const SerialValue& oldValue, const SerialValue& newValue) {
    if (oldValue.IsNumber() && newValue.IsNumber())
        return std::isfinite(oldValue.AsFloat()) && std::isfinite(newValue.AsFloat());
    if (oldValue.IsBool() && newValue.IsBool()) return true;
    if (oldValue.IsString() && newValue.IsString()) return true;
    if (!oldValue.IsArray() || !newValue.IsArray() || oldValue.Size() != newValue.Size())
        return false;
    // Vectors and colors are atomic in this format. Nested payloads and
    // dynamically sized asset arrays need an explicit validator.
    for (usize i = 0; i < oldValue.Size(); ++i) {
        if (!oldValue.At(i).IsNumber() || !newValue.At(i).IsNumber() ||
            !SupportedShape(oldValue.At(i), newValue.At(i))) return false;
    }
    return true;
}

bool Validate(const RecastVariant& variant, std::string& error) {
    if (variant.sourceScene.empty() || variant.sourceScene.size() > 1024 ||
        variant.edits.empty() || variant.edits.size() > kMaxEdits) {
        error = "Variant needs a source scene and a bounded, non-empty edit list.";
        return false;
    }
    std::set<std::tuple<AssetId, std::string_view, std::string_view>> seen;
    for (const auto& edit : variant.edits) {
        const AssetId id = edit.persistentActorId.size() == 32
            ? FromString(edit.persistentActorId) : AssetId{};
        if (!id.IsValid() || !Supported(edit.component) || edit.property.empty() ||
            !SupportedShape(edit.before, edit.after) ||
            !seen.emplace(id, edit.component, edit.property).second) {
            error = "Variant has an invalid actor, unsupported property edit, or duplicate target.";
            return false;
        }
    }
    return true;
}

}  // namespace

std::optional<std::string> EncodeRecastVariant(const RecastVariant& variant, std::string& error) {
    error.clear();
    if (!Validate(variant, error)) return std::nullopt;
    auto doc = SerialValue::MakeObject();
    doc["version"] = kVersion;
    doc["scene"] = variant.sourceScene;
    doc["edits"] = SerialValue::MakeArray();
    for (const auto& edit : variant.edits) {
        auto entry = SerialValue::MakeObject();
        entry["actor"] = edit.persistentActorId;
        entry["component"] = edit.component;
        entry["property"] = edit.property;
        entry["before"] = edit.before;
        entry["after"] = edit.after;
        doc["edits"].PushBack(std::move(entry));
    }
    auto json = WriteJson(doc);
    if (json.size() > kMaxBytes) {
        error = "Variant exceeds the v1 size limit.";
        return std::nullopt;
    }
    return json;
}

std::optional<RecastVariant> DecodeRecastVariant(std::string_view json, std::string& error) {
    error.clear();
    if (json.size() > kMaxBytes) {
        error = "Variant exceeds the v1 size limit.";
        return std::nullopt;
    }
    // v1 values are scalars or flat vectors. Cap nesting before the general
    // JSON parser recurses, including contents of otherwise ignored fields.
    usize depth = 0;
    bool string = false, escape = false;
    for (const char c : json) {
        if (string) {
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') string = false;
        } else if (c == '"') {
            string = true;
        } else if (c == '{' || c == '[') {
            if (++depth > 8) {
                error = "Variant JSON nesting exceeds the v1 limit.";
                return std::nullopt;
            }
        } else if ((c == '}' || c == ']') && depth > 0) {
            --depth;
        }
    }
    const auto doc = ParseJson(json, &error);
    if (!doc) return std::nullopt;
    const auto* version = doc->Find("version");
    const auto* scene = doc->Find("scene");
    const auto* edits = doc->Find("edits");
    if (!version || !version->IsInt() || version->AsInt() != kVersion ||
        !scene || !scene->IsString() || !edits || !edits->IsArray() ||
        edits->Size() > kMaxEdits) {
        error = "Variant header is missing or has an unsupported version.";
        return std::nullopt;
    }
    RecastVariant result{scene->AsString(), {}};
    for (const auto& entry : edits->Elements()) {
        const auto* actor = entry.Find("actor");
        const auto* component = entry.Find("component");
        const auto* property = entry.Find("property");
        const auto* before = entry.Find("before");
        const auto* after = entry.Find("after");
        if (!actor || !actor->IsString() || !component || !component->IsString() ||
            !property || !property->IsString() || !before || !after) {
            error = "Variant edit is incomplete.";
            return std::nullopt;
        }
        result.edits.push_back({0, actor->AsString(), component->AsString(),
                                property->AsString(), *before, *after});
    }
    if (!Validate(result, error)) return std::nullopt;
    return result;
}

bool BuildRecastPreview(const Scene& source, std::string_view sourceKey,
                        const RecastVariant& variant, Scene& preview, std::string& error) {
    error.clear();
    if (&source == &preview || sourceKey != variant.sourceScene) {
        error = "Preview must use a distinct scene and the variant's source scene.";
        return false;
    }
    if (!Validate(variant, error)) return false;
    Scene staged;
    if (!SceneSerializer::Clone(source, staged, &error)) return false;
    for (const auto& edit : variant.edits) {
        const Entity actor = staged.FindByPersistentId(FromString(edit.persistentActorId));
        const auto* component = Components().Find(edit.component);
        if (actor == kNullEntity || !component || !component->has(staged, actor)) {
            error = "Variant actor or component no longer exists.";
            return false;
        }
        SerialValue payload;
        component->write(staged, actor, payload);
        const auto* current = payload.Find(edit.property);
        if (!current || !SupportedShape(*current, edit.after) ||
            (!ValuesMatch(*current, edit.before) && !ValuesMatch(*current, edit.after))) {
            error = "Variant baseline conflict: " + edit.component + "." + edit.property;
            return false;
        }
        if (ValuesMatch(*current, edit.after)) continue;
        payload[edit.property] = edit.after;
        component->read(staged, actor, payload);
        SerialValue applied;
        component->write(staged, actor, applied);
        const auto* checked = applied.Find(edit.property);
        if (!checked || !ValuesMatch(*checked, edit.after)) {
            error = "Variant property was rejected by the component reader.";
            return false;
        }
    }
    preview = std::move(staged);
    return true;
}

}  // namespace Luma::Editor
