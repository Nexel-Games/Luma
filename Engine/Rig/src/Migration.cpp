// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/Migration.h"

#include <array>
#include <fstream>
#include <sstream>
#include <string_view>

#include "Luma/Serialization/Json.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::Rig {
namespace {

constexpr u32 kRigDocVersion = 1;

const char* TemplateKey(RigTemplate type) {
    switch (type) {
        case RigTemplate::Humanoid: return "humanoid";
        case RigTemplate::Quadruped: return "quadruped";
        case RigTemplate::Bird: return "bird";
        case RigTemplate::Mechanical: return "mechanical";
    }
    return "humanoid";
}

RigTemplate TemplateFromKey(std::string_view key) {
    for (RigTemplate t : kRigTemplates)
        if (key == TemplateKey(t)) return t;
    return RigTemplate::Humanoid;
}

const char* ShapeKey(RigControlShape shape) {
    switch (shape) {
        case RigControlShape::Circle: return "circle";
        case RigControlShape::Box: return "box";
        case RigControlShape::Sphere: return "sphere";
        case RigControlShape::Diamond: return "diamond";
        case RigControlShape::Arrow: return "arrow";
        case RigControlShape::Locator: return "locator";
    }
    return "circle";
}

RigControlShape ShapeFromKey(std::string_view key) {
    for (int i = 0; i <= static_cast<int>(RigControlShape::Locator); ++i) {
        const auto s = static_cast<RigControlShape>(i);
        if (key == ShapeKey(s)) return s;
    }
    return RigControlShape::Circle;
}

SerialValue Vec3Array(const Math::Vec3& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(v.x);
    a.PushBack(v.y);
    a.PushBack(v.z);
    return a;
}

Math::Vec3 ReadVec3(const SerialValue* a) {
    if (!a || !a->IsArray() || a->Size() < 3) return {};
    return {static_cast<f32>(a->At(0).AsFloat()), static_cast<f32>(a->At(1).AsFloat()),
            static_cast<f32>(a->At(2).AsFloat())};
}

}  // namespace

RigMigration MigrateSkeleton(std::span<const RigJointInput> joints, RigTemplate type) {
    RigMigration out;
    out.templateType = type;
    out.slots = MakeTemplateSlots(type);
    AutoMapBones(joints, type, out.slots, /*overwrite=*/true);
    out.validation = ValidateBoneMapping(joints, type, out.slots);
    out.rig = BuildControlRig(joints, type, out.slots);
    for (const BoneMappingSlot& s : out.slots) {
        if (!s.required) continue;
        ++out.requiredSlots;
        if (s.jointIndex >= 0) ++out.requiredMapped;
    }
    return out;
}

bool WriteRigDocument(const std::filesystem::path& path, const RigMigration& migration) {
    SerialValue doc = SerialValue::MakeObject();
    doc["version"] = kRigDocVersion;
    doc["template"] = TemplateKey(migration.templateType);
    doc["requiredSlots"] = migration.requiredSlots;
    doc["requiredMapped"] = migration.requiredMapped;

    SerialValue slots = SerialValue::MakeArray();
    for (const BoneMappingSlot& s : migration.slots) {
        SerialValue o = SerialValue::MakeObject();
        o["key"] = s.key;
        o["joint"] = s.jointIndex;
        slots.PushBack(std::move(o));
    }
    doc["slots"] = std::move(slots);

    SerialValue rig = SerialValue::MakeObject();
    rig["name"] = migration.rig.name;
    rig["built"] = migration.rig.success;
    SerialValue controls = SerialValue::MakeArray();
    for (const RigControl& c : migration.rig.controls) {
        SerialValue o = SerialValue::MakeObject();
        o["name"] = c.name;
        o["slot"] = c.slotKey;
        o["category"] = c.category;
        o["joint"] = c.drivenJoint;
        o["parent"] = c.parent;
        o["shape"] = ShapeKey(c.shape);
        o["color"] = Vec3Array(c.color);
        o["size"] = c.size;
        o["pos"] = Vec3Array(c.restPosition);
        o["dir"] = Vec3Array(c.restDirection);
        controls.PushBack(std::move(o));
    }
    rig["controls"] = std::move(controls);
    doc["rig"] = std::move(rig);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << WriteJson(doc, /*pretty=*/true);
    return file.good();
}

std::optional<RigMigration> ReadRigDocument(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::ostringstream text;
    text << file.rdbuf();
    const std::optional<SerialValue> parsed = ParseJson(text.str());
    if (!parsed || !parsed->IsObject()) return std::nullopt;
    const SerialValue& doc = *parsed;

    RigMigration m;
    m.templateType = TemplateFromKey(doc.Find("template") ? doc.Find("template")->AsString() : "humanoid");
    // Start from the template so slot metadata (display/category/required/parent)
    // is present; the document only records each slot's assigned joint.
    m.slots = MakeTemplateSlots(m.templateType);
    if (const SerialValue* slots = doc.Find("slots"); slots && slots->IsArray()) {
        for (const SerialValue& e : slots->Elements()) {
            const std::string key = e.Find("key") ? e.Find("key")->AsString() : std::string{};
            const int joint = e.Find("joint") ? static_cast<int>(e.Find("joint")->AsInt(-1)) : -1;
            for (BoneMappingSlot& s : m.slots)
                if (s.key == key) s.jointIndex = joint;
        }
    }
    for (const BoneMappingSlot& s : m.slots) {
        if (!s.required) continue;
        ++m.requiredSlots;
        if (s.jointIndex >= 0) ++m.requiredMapped;
    }
    if (const SerialValue* rig = doc.Find("rig"); rig && rig->IsObject()) {
        m.rig.name = rig->Find("name") ? rig->Find("name")->AsString() : std::string{};
        m.rig.success = rig->Find("built") && rig->Find("built")->AsBool();
        if (const SerialValue* controls = rig->Find("controls"); controls && controls->IsArray()) {
            for (const SerialValue& e : controls->Elements()) {
                RigControl c;
                if (const SerialValue* v = e.Find("name")) c.name = v->AsString();
                if (const SerialValue* v = e.Find("slot")) c.slotKey = v->AsString();
                if (const SerialValue* v = e.Find("category")) c.category = v->AsString();
                if (const SerialValue* v = e.Find("joint")) c.drivenJoint = static_cast<int>(v->AsInt(-1));
                if (const SerialValue* v = e.Find("parent")) c.parent = static_cast<int>(v->AsInt(-1));
                if (const SerialValue* v = e.Find("shape")) c.shape = ShapeFromKey(v->AsString());
                c.color = ReadVec3(e.Find("color"));
                if (const SerialValue* v = e.Find("size")) c.size = static_cast<f32>(v->AsFloat(0.1));
                c.restPosition = ReadVec3(e.Find("pos"));
                c.restDirection = ReadVec3(e.Find("dir"));
                m.rig.controls.push_back(std::move(c));
            }
        }
    }
    return m;
}

}  // namespace Luma::Rig
