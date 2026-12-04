#include "Luma/Input/Controls/ControlPath.h"

namespace Luma::Input {

namespace {
std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}
}  // namespace

ControlPath ControlPath::Parse(std::string_view path) {
    ControlPath out;
    std::string_view s = Trim(path);

    // Must open with '<Layout>'.
    if (s.size() < 3 || s.front() != '<') return out;
    const usize close = s.find('>');
    if (close == std::string_view::npos || close == 1) return out;  // empty layout

    std::string_view layout = s.substr(1, close - 1);

    // '/control' must follow the closing bracket.
    std::string_view rest = s.substr(close + 1);
    if (rest.empty() || rest.front() != '/') return out;
    std::string_view control = Trim(rest.substr(1));
    if (control.empty()) return out;

    // Layout may be a wildcard or a known/unknown token. An unrecognized token
    // is still structurally valid — it simply resolves to no live device.
    for (char c : layout)
        if (c == '<' || c == '>' || c == '/') return out;

    out.m_layout.assign(layout);
    out.m_control.assign(control);
    out.m_device =
        (layout == "*") ? DeviceType::Unknown : DeviceTypeFromLayout(layout);
    out.m_valid = true;
    return out;
}

ControlPath ControlPath::Make(DeviceType device, std::string_view control) {
    const char* layout = DeviceLayoutName(device);
    if (layout[0] == '\0' || control.empty()) return {};
    ControlPath out;
    out.m_layout = layout;
    out.m_control.assign(control);
    out.m_device = device;
    out.m_valid = true;
    return out;
}

std::string ControlPath::ToString() const {
    if (!m_valid) return {};
    std::string out;
    out.reserve(m_layout.size() + m_control.size() + 3);
    out.push_back('<');
    out += m_layout;
    out += ">/";
    out += m_control;
    return out;
}

}  // namespace Luma::Input
