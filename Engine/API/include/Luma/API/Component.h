#pragma once

#include <string>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"

// Component API — a unified, metadata-driven component access contract built on
// the engine's Component Registry and reflection. Components are addressed by
// their stable registry id ("Transform", "Light", ...). Property access goes
// through the registry's reflection, so typed C++ callers and future
// metadata-driven bindings (Lua/XGraph) share one path. ComponentHandles never
// hold a pointer, so they stay safe after removal/destruction/scene replacement.

namespace Luma::API::ComponentApi {

// Metadata for a property of a component type.
struct PropertyInfo {
    std::string name;
    ApiType type = ApiType::Void;
    std::string displayName;
    std::string category;
    bool readOnly = false;
};

// Metadata for a registered component type.
struct ComponentTypeInfo {
    std::string id;
    std::string displayName;
    std::string category;
    bool userAddable = true;
    std::vector<PropertyInfo> properties;
};

bool Has(const ApiContext& ctx, EntityHandle e, const std::string& type);
VoidResult Add(ApiContext& ctx, EntityHandle e, const std::string& type);
VoidResult Remove(ApiContext& ctx, EntityHandle e, const std::string& type);
VoidResult Reset(ApiContext& ctx, EntityHandle e, const std::string& type);

// Resolves a safe handle to a component present on the entity.
Result<ComponentHandle> Get(const ApiContext& ctx, EntityHandle e, const std::string& type);

// Type metadata.
std::vector<std::string> RegisteredTypes();
Result<ComponentTypeInfo> GetTypeInfo(const std::string& type);
// The registry id a component handle refers to.
Result<std::string> HandleType(const ComponentHandle& handle);

// Property access (reflection-driven). Values travel as ApiValue.
Result<ApiValue> GetProperty(const ApiContext& ctx, const ComponentHandle& handle,
                             const std::string& property);
VoidResult SetProperty(ApiContext& ctx, const ComponentHandle& handle,
                       const std::string& property, const ApiValue& value);

}  // namespace Luma::API::ComponentApi
