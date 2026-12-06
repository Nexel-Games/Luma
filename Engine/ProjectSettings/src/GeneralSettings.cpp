#include "Luma/Settings/GeneralSettings.h"

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

namespace {
// Keeps a free-text field to a sane length so a corrupt/huge file cannot bloat
// the descriptor; trims nothing else.
void Cap(std::string& s, usize max) {
    if (s.size() > max) s.resize(max);
}
}  // namespace

void Sanitize(GeneralSettings& s) {
    Cap(s.displayName, 256);
    Cap(s.companyName, 256);
    Cap(s.productVersion, 64);
    Cap(s.description, 4096);
    Cap(s.copyright, 512);
    Cap(s.iconPath, 1024);
}

SerialValue SaveGeneral(const GeneralSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    out["displayName"] = s.displayName;
    out["companyName"] = s.companyName;
    out["productVersion"] = s.productVersion;
    out["description"] = s.description;
    out["copyright"] = s.copyright;
    out["iconPath"] = s.iconPath;
    return out;
}

GeneralSettings LoadGeneral(const SerialValue& section) {
    GeneralSettings s;
    s.displayName = ReadString(section, "displayName", s.displayName);
    s.companyName = ReadString(section, "companyName", s.companyName);
    s.productVersion = ReadString(section, "productVersion", s.productVersion);
    s.description = ReadString(section, "description", s.description);
    s.copyright = ReadString(section, "copyright", s.copyright);
    s.iconPath = ReadString(section, "iconPath", s.iconPath);
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings
