#include "Luma/Editor/InspectorDrawers.h"

#include <algorithm>
#include <cmath>

#include "Luma/Core/Log.h"
#include "Luma/Serialization/Json.h"

namespace Luma::Editor {

using Slate::Rect;

// --- InspectorColorPickers --------------------------------------------------------

Slate::ColorPickerPopup& InspectorColorPickers::Use(u64 rowId) {
    auto& slot = m_pickers[rowId];
    if (!slot) slot = std::make_unique<Slate::ColorPickerPopup>();
    if (std::find(m_used.begin(), m_used.end(), rowId) == m_used.end()) m_used.push_back(rowId);
    return *slot;
}

void InspectorColorPickers::BeginFrame() { m_used.clear(); }

void InspectorColorPickers::DrawPanels(Slate::Context& ui) {
    for (auto& [id, picker] : m_pickers) {
        const bool used = std::find(m_used.begin(), m_used.end(), id) != m_used.end();
        if (!used) {
            picker->Close();  // its row is gone (component removed / selection changed)
            continue;
        }
        picker->DrawPanel(ui);
    }
}

void InspectorColorPickers::CloseAll() {
    for (auto& [id, picker] : m_pickers) picker->Close();
}

// --- InspectorRows ----------------------------------------------------------------

InspectorRows::InspectorRows(Slate::Context& ui_, Panels::PanelContext& panel_, Scene& scene_,
                             Entity entity_, f32 x_, f32 y_, f32 w_,
                             InspectorColorPickers& pickers)
    : ui(ui_), panel(panel_), scene(scene_), entity(entity_), x(x_), y(y_), w(w_),
      panelLeft(x_ - 12.0f), panelRight(x_ + w_ + 12.0f), m_pickers(pickers) {}

f32 InspectorRows::NameColumn() const { return std::clamp(w * 0.36f, 96.0f, 180.0f); }

void InspectorRows::Grid(f32 top, f32 h, f32 divX) {
    const Slate::Color line = ui.theme().propertyDivider;
    ui.Panel({panelLeft, top + h - 1.0f, panelRight - panelLeft, 1.0f}, line);
    if (divX > panelLeft) ui.Panel({divX, top, 1.0f, h - 1.0f}, line);
}

u64 InspectorRows::RowId(std::string_view key, Entity entity) {
    const u64 e = static_cast<u64>(entt::to_integral(entity)) + 1;
    return Slate::Context::ID(key) ^ (e * 0x9E3779B97F4A7C15ull);
}

void InspectorRows::SubHeading(std::string_view text) {
    y += 4.0f;
    ui.LabelIn({x, y, w, 20}, text, ui.theme().accent);
    Grid(y - 2.0f, 26.0f, 0.0f);
    y += 28.0f;
}

// Property rows are 22 px controls in 28 px bands (3 px above, 3 below): name
// in the name column, the editor in the value column, then the grid lines.
#define LUMA_ROW_BEGIN(label)                                              \
    const f32 nameCol = NameColumn();                                      \
    ui.LabelIn({x, y, nameCol - 8.0f, kRowHeight}, label, ui.theme().textDim); \
    const Slate::Rect value{x + nameCol, y, w - nameCol, kRowHeight}
#define LUMA_ROW_END()                          \
    Grid(y - 3.0f, kRowStep, x + nameCol - 6.0f); \
    y += kRowStep

// Feeds a numeric widget's edit lifecycle into the frame's property-edit signal
// (so EditorScreen can record one undo step per scrub / typed value).
void InspectorRows::ReportNumeric(const Slate::NumericResult& r) {
    if (!panel.propertyEdit) return;
    auto& s = *panel.propertyEdit;
    s.changed |= r.changed;
    s.dragStarted |= r.dragStarted;
    s.dragEnded |= r.dragEnded;
}

void InspectorRows::ReportDiscrete(bool changed) {
    if (panel.propertyEdit && changed) panel.propertyEdit->changed = true;
}

bool InspectorRows::Float(std::string_view label, std::string_view key, f32& v,
                          const Slate::SpinBoxOptions& options) {
    LUMA_ROW_BEGIN(label);
    const Slate::NumericResult r = ui.SpinBox(Id(key), value, v, options);
    ReportNumeric(r);
    LUMA_ROW_END();
    return r.changed;
}

bool InspectorRows::Int(std::string_view label, std::string_view key, i32& v,
                        const Slate::SpinBoxOptions& options) {
    LUMA_ROW_BEGIN(label);
    const Slate::NumericResult r = ui.SpinBoxInt(Id(key), value, v, options);
    ReportNumeric(r);
    LUMA_ROW_END();
    return r.changed;
}

bool InspectorRows::Vec3(std::string_view label, std::string_view key, Math::Vec3& v) {
    LUMA_ROW_BEGIN(label);
    const Slate::NumericResult r = ui.VectorField(Id(key), value, &v.x, 3);
    ReportNumeric(r);
    LUMA_ROW_END();
    return r.changed;
}

bool InspectorRows::Vec2(std::string_view label, std::string_view key, Math::Vec2& v) {
    LUMA_ROW_BEGIN(label);
    const Slate::NumericResult r = ui.VectorField(Id(key), value, &v.x, 2);
    ReportNumeric(r);
    LUMA_ROW_END();
    return r.changed;
}

bool InspectorRows::Check(std::string_view label, std::string_view key, bool& v, f32 indent) {
    LUMA_ROW_BEGIN(label);
    const bool changed =
        ui.Checkbox(Id(key), {value.x + indent, y + 2.0f, 18.0f, 18.0f}, "", v);
    ReportDiscrete(changed);
    LUMA_ROW_END();
    return changed;
}

bool InspectorRows::Combo(std::string_view label, std::string_view key,
                          const std::vector<std::string>& items, int& current) {
    LUMA_ROW_BEGIN(label);
    const int picked = ui.Combo(Id(key), value, items, current);
    LUMA_ROW_END();
    if (picked == current) return false;
    current = picked;
    ReportDiscrete(true);
    return true;
}

bool InspectorRows::Text(std::string_view label, std::string_view key, std::string& v) {
    LUMA_ROW_BEGIN(label);
    const std::string before = v;
    ui.TextField(Id(key), value, v);
    const bool changed = v != before;
    if (panel.propertyEdit) {
        panel.propertyEdit->changed |= changed;
        // Keep the undo session open while the field has keyboard focus, so the
        // whole typed value becomes one step (closed when focus leaves).
        if (ui.IsFieldFocused(Id(key))) panel.propertyEdit->active = true;
    }
    LUMA_ROW_END();
    return changed;
}

void InspectorRows::Color(std::string_view label, std::string_view key,
                          const Math::Vec3& current,
                          std::function<void(const Math::Vec3&)> set) {
    auto toColor = [](const Math::Vec3& c) {
        return Slate::Color::RGB(
            static_cast<u8>(std::clamp(c.x, 0.0f, 1.0f) * 255.0f + 0.5f),
            static_cast<u8>(std::clamp(c.y, 0.0f, 1.0f) * 255.0f + 0.5f),
            static_cast<u8>(std::clamp(c.z, 0.0f, 1.0f) * 255.0f + 0.5f));
    };
    LUMA_ROW_BEGIN(label);
    Slate::ColorPickerPopup& popup = m_pickers.Use(Id(key));
    popup.OnColorChanged = [set = std::move(set)](const Slate::Color& c) {
        set(Math::Vec3(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f));
    };
    popup.SetColor(toColor(current));  // follows the component (no-op while editing)
    popup.DrawSwatch(ui, {value.x, y + 2, value.w, 18});
    // While the picker is open the colour is being edited: keep the undo session
    // open so the whole pick becomes one step (the swatch's panel applies the
    // change later this frame, and the diff at session end captures it).
    if (panel.propertyEdit && popup.IsOpen()) panel.propertyEdit->active = true;
    LUMA_ROW_END();
}

void InspectorRows::ReadOnly(std::string_view label, std::string_view text) {
    LUMA_ROW_BEGIN(label);
    ui.LabelIn(value, text, ui.theme().textDisabled);
    LUMA_ROW_END();
}

#undef LUMA_ROW_BEGIN
#undef LUMA_ROW_END

void InspectorRows::Note(std::string_view text, Slate::Color color) {
    ui.LabelIn({x, y, w, kRowHeight}, text, color);
    y += kRowStep;
}

// --- InspectorDrawerRegistry ------------------------------------------------------

InspectorDrawerRegistry::InspectorDrawerRegistry() : m_alive(std::make_shared<int>(0)) {}

RegistrationToken InspectorDrawerRegistry::Register(InspectorDrawer drawer, std::string* error) {
    auto fail = [error](std::string message) {
        LUMA_LOG_ERROR("Inspector", "{}", message);
        if (error) *error = std::move(message);
        return RegistrationToken{};
    };
    if (drawer.componentId.empty()) return fail("inspector drawer rejected: component id is empty");
    if (drawer.owner.empty()) {
        return fail("inspector drawer for '" + drawer.componentId + "' rejected: owner is empty");
    }
    if (!drawer.hidden && !drawer.draw) {
        return fail("inspector drawer for '" + drawer.componentId +
                    "' rejected: missing draw callback");
    }
    if (const InspectorDrawer* existing = Find(drawer.componentId)) {
        return fail("an inspector drawer for '" + drawer.componentId +
                    "' is already registered (by '" + existing->owner + "')");
    }
    const u64 handle = m_nextHandle++;
    m_entries.push_back({handle, std::make_unique<InspectorDrawer>(std::move(drawer))});
    ++m_revision;
    return RegistrationToken(m_alive, [this, handle] {
        auto it = std::find_if(m_entries.begin(), m_entries.end(),
                               [handle](const Entry& e) { return e.handle == handle; });
        if (it == m_entries.end()) return;
        m_entries.erase(it);
        ++m_revision;
    });
}

const InspectorDrawer* InspectorDrawerRegistry::Find(std::string_view componentId) const {
    for (const Entry& e : m_entries) {
        if (e.drawer->componentId == componentId) return e.drawer.get();
    }
    return nullptr;
}

std::vector<const InspectorDrawer*> InspectorDrawerRegistry::All() const {
    std::vector<const InspectorDrawer*> out;
    out.reserve(m_entries.size());
    for (const Entry& e : m_entries) out.push_back(e.drawer.get());
    return out;
}

InspectorDrawerRegistry& InspectorDrawers() {
    static InspectorDrawerRegistry registry;
    return registry;
}

// --- Default (reflection) drawer --------------------------------------------------

namespace {

bool IsNumberPair(const SerialValue& v) {
    if (!v.IsArray() || v.Size() != 2) return false;
    for (const SerialValue& e : v.Elements()) {
        if (!e.IsNumber()) return false;
    }
    return true;
}

bool IsNumberTriple(const SerialValue& v) {
    if (!v.IsArray() || v.Size() != 3) return false;
    for (const SerialValue& e : v.Elements()) {
        if (!e.IsNumber()) return false;
    }
    return true;
}

bool IsStringList(const SerialValue& v) {
    if (!v.IsArray()) return false;
    for (const SerialValue& e : v.Elements()) {
        if (!e.IsString()) return false;
    }
    return true;
}

Slate::SpinBoxOptions RangeOptions(const PropertyMeta& meta, bool integer) {
    Slate::SpinBoxOptions o;
    o.speed = integer ? 0.1 : 0.01;
    if (meta.hasRange) {
        o.min = meta.rangeMin;
        o.max = meta.rangeMax;
        o.sliderMin = meta.rangeMin;
        o.sliderMax = meta.rangeMax;
    }
    if (integer) o.delta = 1.0;
    return o;
}

Math::Vec3 ReadVec3(const SerialValue& v) {
    return Math::Vec3(static_cast<f32>(v.At(0).AsFloat()), static_cast<f32>(v.At(1).AsFloat()),
                      static_cast<f32>(v.At(2).AsFloat()));
}

SerialValue WriteVec3(const Math::Vec3& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    return a;
}

}  // namespace

std::vector<ReflectedRow> BuildReflectedRows(const ComponentDesc& desc,
                                             const SerialValue& payload) {
    std::vector<ReflectedRow> rows;
    if (!desc.reflection) return rows;
    const TypeInfoBase& info = *desc.reflection;
    for (usize i = 0; i < info.PropertyCount(); ++i) {
        const PropertyMeta& meta = info.PropertyMetaAt(i);
        if (meta.hidden) continue;
        ReflectedRow row;
        row.property = i;
        row.name = info.PropertyName(i);
        row.label = meta.displayName.empty() ? PrettyPropertyName(row.name) : meta.displayName;
        row.category = meta.category.empty() ? std::string{} : PrettyPropertyName(meta.category);
        row.tooltip = meta.tooltip;
        row.readOnly = meta.readOnly;
        const SerialValue* value = payload.Find(row.name);
        if (!value) {
            row.kind = ReflectedRow::Kind::Other;
            row.readOnly = true;
        } else if (value->IsBool()) {
            row.kind = ReflectedRow::Kind::Bool;
        } else if (value->IsInt() && !meta.enumNames.empty()) {
            row.kind = ReflectedRow::Kind::Enum;
        } else if (value->IsInt()) {
            row.kind = ReflectedRow::Kind::Int;
        } else if (value->IsFloat()) {
            row.kind = ReflectedRow::Kind::Float;
        } else if (value->IsString()) {
            row.kind = ReflectedRow::Kind::String;
        } else if (IsNumberPair(*value)) {
            row.kind = ReflectedRow::Kind::Vec2;
        } else if (IsNumberTriple(*value)) {
            row.kind = meta.color ? ReflectedRow::Kind::Color : ReflectedRow::Kind::Vec3;
        } else if (IsStringList(*value)) {
            row.kind = ReflectedRow::Kind::StringList;
            row.readOnly = true;
        } else {
            row.kind = ReflectedRow::Kind::Other;
            row.readOnly = true;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

void DrawReflectedComponent(InspectorRows& rows, const ComponentDesc& desc,
                            std::string_view customProperty, std::string_view secondCustomProperty) {
    if (!desc.reflection) {
        rows.Note("No editable properties.", rows.ui.theme().textDim);
        return;
    }
    SerialValue payload;
    desc.write(rows.scene, rows.entity, payload);
    const std::vector<ReflectedRow> layout = BuildReflectedRows(desc, payload);
    if (layout.empty()) {
        rows.Note("No editable properties.", rows.ui.theme().textDim);
        return;
    }

    bool dirty = false;
    std::string category;
    for (const ReflectedRow& row : layout) {
        if (row.name == customProperty || row.name == secondCustomProperty) continue;
        if (!row.category.empty() && row.category != category && row.category != desc.displayName) {
            rows.SubHeading(row.category);
        }
        category = row.category;
        const PropertyMeta& meta = desc.reflection->PropertyMetaAt(row.property);
        const std::string key = "refl." + desc.id + "." + row.name;
        SerialValue& value = payload[row.name];
        const f32 rowTop = rows.y;

        if (row.readOnly) {
            std::string text;
            if (row.kind == ReflectedRow::Kind::StringList) {
                for (const SerialValue& s : value.Elements()) {
                    if (!text.empty()) text += ", ";
                    text += s.AsString().empty() ? std::string("(empty)") : s.AsString();
                }
            } else if (value.IsString()) {
                text = value.AsString();
            } else {
                text = WriteJson(value, false);
            }
            rows.ReadOnly(row.label, text);
        } else {
            switch (row.kind) {
                case ReflectedRow::Kind::Bool: {
                    bool v = value.AsBool();
                    if (rows.Check(row.label, key, v)) {
                        value = SerialValue(v);
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Int: {
                    i32 v = static_cast<i32>(value.AsInt());
                    if (rows.Int(row.label, key, v, RangeOptions(meta, true))) {
                        value = SerialValue(static_cast<i64>(v));
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Float: {
                    f32 v = static_cast<f32>(value.AsFloat());
                    if (rows.Float(row.label, key, v, RangeOptions(meta, false))) {
                        value = SerialValue(static_cast<f64>(v));
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Enum: {
                    int current = static_cast<int>(value.AsInt());
                    if (current < 0 || current >= static_cast<int>(meta.enumNames.size())) {
                        current = 0;
                    }
                    if (rows.Combo(row.label, key, meta.enumNames, current)) {
                        value = SerialValue(static_cast<i64>(current));
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::String: {
                    std::string v = value.AsString();
                    if (rows.Text(row.label, key, v)) {
                        value = SerialValue(v);
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Vec2: {
                    Math::Vec2 v{static_cast<f32>(value.At(0).AsFloat(0.0)), static_cast<f32>(value.At(1).AsFloat(0.0))};
                    if (rows.Vec2(row.label, key, v)) {
                        SerialValue a = SerialValue::MakeArray();
                        a.PushBack(static_cast<f64>(v.x));
                        a.PushBack(static_cast<f64>(v.y));
                        value = a;
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Vec3: {
                    Math::Vec3 v = ReadVec3(value);
                    if (rows.Vec3(row.label, key, v)) {
                        value = WriteVec3(v);
                        dirty = true;
                    }
                    break;
                }
                case ReflectedRow::Kind::Color: {
                    // The picker reports changes later in the frame; look the
                    // component type up again then (it may have been removed).
                    Scene* scene = &rows.scene;
                    const Entity entity = rows.entity;
                    const std::string id = desc.id;
                    const std::string name = row.name;
                    rows.Color(row.label, key, ReadVec3(value),
                               [scene, entity, id, name](const Math::Vec3& c) {
                                   const ComponentDesc* d = Components().Find(id);
                                   if (!d || !scene->IsValid(entity) || !d->has(*scene, entity)) {
                                       return;
                                   }
                                   SerialValue p;
                                   d->write(*scene, entity, p);
                                   p[name] = WriteVec3(c);
                                   d->read(*scene, entity, p);
                               });
                    break;
                }
                case ReflectedRow::Kind::StringList:
                case ReflectedRow::Kind::Other:
                    break;
            }
        }
        if (!row.tooltip.empty()) {
            rows.ui.Tooltip(rows.Id(key + ".tip"),
                            {rows.x, rowTop, InspectorRows::kLabelWidth, InspectorRows::kRowHeight},
                            row.label + "\n" + row.tooltip);
        }
    }
    if (dirty) desc.read(rows.scene, rows.entity, payload);
}

std::string MissingComponentLabel(const UnresolvedComponent& component) {
    const std::string owner = component.owner.empty() ? std::string("unknown") : component.owner;
    return component.id + " (plugin " + owner + " not loaded) \xE2\x80\x94 data kept";
}

}  // namespace Luma::Editor
