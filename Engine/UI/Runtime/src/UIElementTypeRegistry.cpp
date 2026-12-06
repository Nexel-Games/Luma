#include "Luma/UI/UIElementTypeRegistry.h"

#include <algorithm>

#include "Luma/Core/Log.h"

namespace Luma::UI {

ElementTypeRegistry::ElementTypeRegistry() : m_alive(std::make_shared<int>(0)) {}

RegistrationToken ElementTypeRegistry::Register(ElementTypeDescriptor descriptor,
                                                std::string* error) {
    auto fail = [error](std::string message) {
        LUMA_LOG_ERROR("UI", "{}", message);
        if (error) *error = std::move(message);
        return RegistrationToken{};
    };
    if (descriptor.id.empty()) return fail("UI element type rejected: id is empty");
    if (descriptor.displayName.empty()) return fail("UI element type rejected: display name is empty");
    if (descriptor.category.empty()) return fail("UI element type rejected: category is empty");
    if (descriptor.owner.empty()) return fail("UI element type rejected: owner is empty");
    if (const auto* existing = Find(descriptor.id)) {
        return fail("UI element type '" + descriptor.id + "' is already registered by '" +
                    existing->owner + "'");
    }
    const u64 handle = m_nextHandle++;
    m_entries.push_back({handle, std::make_unique<ElementTypeDescriptor>(std::move(descriptor))});
    ++m_revision;
    return RegistrationToken(m_alive, [this, handle] {
        auto it = std::find_if(m_entries.begin(), m_entries.end(),
                               [handle](const Entry& entry) { return entry.handle == handle; });
        if (it == m_entries.end()) return;
        m_entries.erase(it);
        ++m_revision;
    });
}

const ElementTypeDescriptor* ElementTypeRegistry::Find(std::string_view id) const {
    for (const Entry& entry : m_entries)
        if (entry.descriptor->id == id) return entry.descriptor.get();
    return nullptr;
}

std::vector<const ElementTypeDescriptor*> ElementTypeRegistry::All() const {
    std::vector<const ElementTypeDescriptor*> result;
    result.reserve(m_entries.size());
    for (const Entry& entry : m_entries) result.push_back(entry.descriptor.get());
    return result;
}

ElementTypeRegistry& ElementTypes() {
    static ElementTypeRegistry registry;
    static RegistrationSet builtins = RegisterBuiltinElementTypes(registry);
    return registry;
}

RegistrationSet RegisterBuiltinElementTypes(ElementTypeRegistry& registry) {
    RegistrationSet result;
    auto add = [&](std::string id, std::string name, std::string category,
                   std::vector<std::string> required = {}) {
        result.Add(registry.Register({std::move(id), std::move(name), std::move(category),
                                      "Engine", std::move(required), {}}));
    };
    add("RootCanvas", "Root Canvas", "Layout", {"RectTransform"});
    add("Container", "Container", "Layout", {"RectTransform"});
    add("Panel", "Panel", "Layout", {"RectTransform", "Visual"});
    add("Text", "Text", "Typography", {"RectTransform", "Text"});
    add("Image", "Image", "Visual", {"RectTransform", "Image"});
    add("Rectangle", "Rectangle", "Visual", {"RectTransform", "Visual"});
    add("Shape", "Shape", "Visual", {"RectTransform", "Visual"});
    add("Button", "Button", "Interaction", {"RectTransform", "Visual", "Interaction"});
    add("ProgressBar", "Progress Bar", "Controls", {"RectTransform", "Visual"});
    return result;
}

}  // namespace Luma::UI
