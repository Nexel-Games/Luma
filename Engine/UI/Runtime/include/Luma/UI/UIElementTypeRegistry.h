#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Registration.h"
#include "Luma/UI/UITypes.h"

namespace Luma::UI {

struct ElementTypeDescriptor {
    ElementTypeId id;
    std::string displayName;
    std::string category;
    std::string owner;
    std::vector<std::string> requiredComponents;
    std::vector<std::string> optionalComponents;
};

class ElementTypeRegistry {
public:
    ElementTypeRegistry();
    ElementTypeRegistry(const ElementTypeRegistry&) = delete;
    ElementTypeRegistry& operator=(const ElementTypeRegistry&) = delete;

    RegistrationToken Register(ElementTypeDescriptor descriptor, std::string* error = nullptr);
    const ElementTypeDescriptor* Find(std::string_view id) const;
    std::vector<const ElementTypeDescriptor*> All() const;
    u64 Revision() const { return m_revision; }

private:
    struct Entry {
        u64 handle = 0;
        std::unique_ptr<ElementTypeDescriptor> descriptor;
    };
    std::vector<Entry> m_entries;
    std::shared_ptr<void> m_alive;
    u64 m_nextHandle = 1;
    u64 m_revision = 0;
};

ElementTypeRegistry& ElementTypes();
RegistrationSet RegisterBuiltinElementTypes(ElementTypeRegistry& registry);

}  // namespace Luma::UI
