#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Slate/Context.h"

// RowLayout: the shared "Editor Preferences" row styling used by every Project
// Settings page — a section heading bar, then label | divider | control rows
// laid out down the page body, each label carrying a tooltip. Extracted from
// GraphicsPages so all settings pages look identical. Pages that need a custom
// control (a list row, a button) use CustomRow()/Area()/y() to lay out by hand.

namespace Luma::Editor::Panels {

class RowLayout {
public:
    RowLayout(Slate::Context& ui, const Slate::Rect& area, std::string_view idPrefix)
        : m_ui(ui), m_area(area), m_y(area.y), m_prefix(idPrefix) {}

    Slate::Context& ui() { return m_ui; }
    const Slate::Rect& Area() const { return m_area; }
    f32 y() const { return m_y; }

    u64 Id(std::string_view key) const {
        return Slate::Context::ID(std::string(m_prefix) + "." + std::string(key));
    }

    // Section header bar (Editor Preferences style).
    void Heading(std::string_view text) {
        if (m_y > m_area.y) m_y += 9.0f;
        const Slate::Rect header{m_area.x, m_y, m_area.w, 29.0f};
        m_ui.Panel(header, m_ui.theme().surface3);
        m_ui.Heading(header.Inset(10.0f, 0.0f), text, m_ui.theme().text);
        m_y += 29.0f;
    }

    // Property row: label | divider | control. Returns the control rect.
    Slate::Rect Row(std::string_view key, std::string_view label, std::string_view tooltip,
                    f32 controlW = 0.0f) {
        const Slate::Rect line{m_area.x, m_y, m_area.w, 34.0f};
        m_y += 34.0f;
        m_ui.Panel(line, m_ui.theme().surface1);
        const f32 labelWidth = m_area.w * 0.43f;
        Slate::Rect field = m_ui.PropertyRow(line, label, labelWidth);
        m_ui.Panel({field.x - 7.0f, line.y, 1.0f, line.h}, m_ui.theme().propertyDivider);
        if (!tooltip.empty()) {
            m_ui.Tooltip(Id(std::string(key) + ".tip"), {line.x, line.y, labelWidth, line.h},
                         std::string(label) + "\n" + std::string(tooltip));
        }
        const f32 w = controlW > 0.0f ? controlW : 164.0f;
        field.w = std::max(std::min(field.w, w), 40.0f);
        return field;
    }

    // A full-width striped row the caller fills itself (list entries, buttons).
    // Returns the row rect; advances the cursor by `height`.
    Slate::Rect CustomRow(f32 height) {
        const Slate::Rect line{m_area.x, m_y, m_area.w, height};
        m_ui.Panel(line, m_ui.theme().surface1);
        m_y += height;
        return line;
    }

    void Gap(f32 h) { m_y += h; }

    void Note(std::string_view text) {
        const Slate::Rect line{m_area.x, m_y, m_area.w, 26.0f};
        m_ui.Panel(line, m_ui.theme().surface1);
        m_ui.LabelIn(line.Inset(10.0f, 0.0f), text, m_ui.theme().textDim);
        m_y += 26.0f;
    }

    bool Check(std::string_view key, std::string_view label, std::string_view tooltip, bool& value) {
        const Slate::Rect r = Row(key, label, tooltip, 22.0f);
        return m_ui.Checkbox(Id(key), {r.x, r.y + 2.0f, 18.0f, 18.0f}, "", value);
    }

    bool Choice(std::string_view key, std::string_view label, std::string_view tooltip,
                const std::vector<std::string>& items, int& index) {
        const Slate::Rect r = Row(key, label, tooltip, 220.0f);
        const int picked = m_ui.Combo(Id(key), r, items, index);
        if (picked == index || picked < 0 || picked >= static_cast<int>(items.size())) return false;
        index = picked;
        return true;
    }

    bool Number(std::string_view key, std::string_view label, std::string_view tooltip, f32& value,
                const Slate::SpinBoxOptions& options) {
        const Slate::Rect r = Row(key, label, tooltip, 160.0f);
        return m_ui.SpinBox(Id(key), r, value, options).changed;
    }

    bool Integer(std::string_view key, std::string_view label, std::string_view tooltip, i32& value,
                 const Slate::SpinBoxOptions& options) {
        const Slate::Rect r = Row(key, label, tooltip, 160.0f);
        return m_ui.SpinBoxInt(Id(key), r, value, options).changed;
    }

    // Single-line text field row; returns true when the text changed this frame.
    bool Text(std::string_view key, std::string_view label, std::string_view tooltip,
              std::string& value, std::string_view placeholder = {}) {
        const Slate::Rect r = Row(key, label, tooltip, 260.0f);
        return m_ui.TextField(Id(key), r, value, placeholder);
    }

private:
    Slate::Context& m_ui;
    Slate::Rect m_area;
    f32 m_y;
    std::string_view m_prefix;
};

// Index of `v` in `values`, or 0 when absent (used to map an enum-ish numeric
// value onto a Combo index).
inline int IndexOf(const std::vector<u32>& values, u32 v) {
    const auto it = std::find(values.begin(), values.end(), v);
    return it == values.end() ? 0 : static_cast<int>(it - values.begin());
}

}  // namespace Luma::Editor::Panels
