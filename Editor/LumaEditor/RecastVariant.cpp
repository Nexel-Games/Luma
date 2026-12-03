#include "RecastVariant.h"

#include <cmath>
#include <set>
#include <tuple>
#include <utility>

#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/ComponentReflection.h"
#include "Luma/Scene/Hierarchy.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Serialization/Json.h"

namespace Luma::Editor {
namespace {

constexpr usize kMaxBytes = 1024 * 1024;
constexpr usize kMaxEdits = 4096;
constexpr i64 kVersion = 2;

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

AssetId ReadActorId(std::string_view text) {
    return text.size() == 32 ? FromString(text) : AssetId{};
}

bool SafeActorComponents(const SerialValue& payload) {
    const auto* name = payload.Find("Name");
    const auto* transform = payload.Find("Transform");
    if (!name || !transform || !name->IsObject() || !transform->IsObject()) return false;
    for (const auto& [key, value] : payload.Members()) {
        if (!value.IsObject() || (key != "Name" && key != "Transform" && key != "MeshRenderer" && key != "Light"))
            return false;
    }
    return true;
}

bool IsRootLeaf(const Scene& scene, Entity actor) {
    return ParentOf(scene, actor) == kNullEntity && ChildrenOf(scene, actor).empty();
}

bool Validate(const RecastVariant& variant, std::string& error) {
    if (variant.sourceScene.empty() || variant.sourceScene.size() > 1024 ||
        (variant.edits.empty() && variant.actors.empty()) || variant.edits.size() > kMaxEdits ||
        variant.actors.size() > kMaxEdits - variant.edits.size()) {
        error = "Variant needs a source scene and a bounded, non-empty edit list.";
        return false;
    }
    std::set<AssetId> actorTargets;
    for (const auto& operation : variant.actors) {
        const AssetId id = ReadActorId(operation.actorId);
        if (!id.IsValid() || !SafeActorComponents(operation.components) ||
            !actorTargets.insert(id).second) {
            error = "Variant has an invalid, unsupported, or duplicate root-actor edit.";
            return false;
        }
    }
    std::set<std::tuple<AssetId, std::string_view, std::string_view>> seen;
    for (const auto& edit : variant.edits) {
        const AssetId id = edit.persistentActorId.size() == 32
            ? FromString(edit.persistentActorId) : AssetId{};
        if (!id.IsValid() || !Supported(edit.component) || edit.property.empty() ||
            !SupportedShape(edit.before, edit.after) || actorTargets.contains(id) ||
            !seen.emplace(id, edit.component, edit.property).second) {
            error = "Variant has an invalid actor, unsupported property edit, or duplicate target.";
            return false;
        }
    }
    return true;
}

}  // namespace

std::optional<RecastActorEdit> CaptureRecastRootActor(const Scene& scene, Entity actor,
                                                    RecastActorEditKind kind) {
    const AssetId id = scene.PersistentId(actor);
    if (!id.IsValid() || !IsRootLeaf(scene, actor)) return std::nullopt;
    SerialValue owners = SerialValue::MakeObject();
    auto payload = SceneSerializer::WriteComponents(scene, actor, owners);
    if (!SafeActorComponents(payload) || owners.Size() != 0) return std::nullopt;
    return RecastActorEdit{kind, ToString(id), std::move(payload)};
}

void CaptureRecastGizmoTransform(Entity actor, const AssetId& actorId,
                                 const TransformComponent& before, const TransformComponent& after,
                                 RecastInspectorJournal& journal, std::vector<RecastActorEdit>& actors) {
    if (!actorId.IsValid()) return;
    const auto id = ToString(actorId);
    SerialValue prior = SerialValue::MakeObject();
    SerialValue next = SerialValue::MakeObject();
    prior["Transform"] = SerializeObject(before);
    next["Transform"] = SerializeObject(after);
    const auto placed = std::find_if(actors.begin(), actors.end(), [&](const auto& operation) {
        return operation.kind == RecastActorEditKind::Add && operation.actorId == id;
    });
    if (placed == actors.end()) {
        journal.Record(static_cast<u32>(actor), prior, next, id);
        return;
    }
    // Leave any field the gizmo didn't touch as it was at placement. A runtime
    // rotation that happened between drag updates is not an editor change.
    RecastInspectorJournal frame;
    frame.Record(static_cast<u32>(actor), prior, next, id);
    for (const auto& changed : frame.Edits())
        placed->components["Transform"][changed.property] = changed.after;
}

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
    doc["actors"] = SerialValue::MakeArray();
    for (const auto& operation : variant.actors) {
        auto entry = SerialValue::MakeObject();
        entry["kind"] = operation.kind == RecastActorEditKind::Add ? "add" : "remove";
        entry["id"] = operation.actorId;
        entry["components"] = operation.components;
        doc["actors"].PushBack(std::move(entry));
    }
    auto json = WriteJson(doc);
    if (json.size() > kMaxBytes) {
        error = "Variant exceeds the size limit.";
        return std::nullopt;
    }
    return json;
}

std::optional<RecastVariant> DecodeRecastVariant(std::string_view json, std::string& error) {
    error.clear();
    if (json.size() > kMaxBytes) {
        error = "Variant exceeds the size limit.";
        return std::nullopt;
    }
    // Property values are scalars or flat vectors; root snapshots add one level. Cap nesting before the general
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
                error = "Variant JSON nesting exceeds the limit.";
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
    const auto* actors = doc->Find("actors");
    if (!version || !version->IsInt() ||
        (version->AsInt() != 1 && version->AsInt() != kVersion) ||
        (version->AsInt() == kVersion && (!actors || !actors->IsArray() || actors->Size() > kMaxEdits)) ||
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
    if (version->AsInt() == kVersion) {
        for (const auto& entry : actors->Elements()) {
            const auto* kind = entry.Find("kind");
            const auto* id = entry.Find("id");
            const auto* components = entry.Find("components");
            const std::string action = kind ? kind->AsString() : std::string{};
            if ((action != "add" && action != "remove") || !id || !id->IsString() || !components) {
                error = "Variant root-actor edit is incomplete.";
                return std::nullopt;
            }
            result.actors.push_back({action == "add" ? RecastActorEditKind::Add : RecastActorEditKind::Remove,
                                     id->AsString(), *components});
        }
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
    for (const auto& operation : variant.actors) {
        const AssetId id = ReadActorId(operation.actorId);
        const Entity existing = staged.FindByPersistentId(id);
        SerialValue owners = SerialValue::MakeObject();
        if (operation.kind == RecastActorEditKind::Remove) {
            if (existing == kNullEntity || !IsRootLeaf(staged, existing) ||
                !ValuesMatch(SceneSerializer::WriteComponents(staged, existing, owners), operation.components)) {
                error = "Removal conflict: the original actor changed, moved in the hierarchy, or is missing.";
                return false;
            }
            staged.DestroyEntity(existing);
        } else {
            if (existing != kNullEntity) {
                error = "Placement conflict: this actor identity already exists.";
                return false;
            }
            const Entity actor = staged.CreateEntity("Recast Actor");
            staged.Registry().replace<SceneEntityIdentity>(actor, id);
            SceneSerializer::ReadComponents(staged, actor, operation.components, nullptr);
            if (!ValuesMatch(SceneSerializer::WriteComponents(staged, actor, owners), operation.components)) {
                error = "Placed actor payload was rejected by the scene component readers.";
                return false;
            }
        }
    }
    preview = std::move(staged);
    return true;
}

}  // namespace Luma::Editor
