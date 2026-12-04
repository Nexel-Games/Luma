#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Result.h"
#include "Luma/API/Types.h"
#include "Luma/API/Version.h"

// Centralized API function registration, reflection and invocation. A function
// is described once (identity, metadata, parameter and return types, execution
// restrictions) alongside a single callable. The same registration drives
// future Lua binding generation and XGraph node generation, so the three
// languages never duplicate a description or an implementation.

namespace Luma::API {

// A stable, address-independent function identity. Serialized XGraph nodes
// reference functions by this id, so it must not depend on runtime addresses.
struct FunctionId {
    u64 value = 0;

    bool IsValid() const noexcept { return value != 0; }
    bool operator==(const FunctionId& o) const noexcept { return value == o.value; }
    bool operator!=(const FunctionId& o) const noexcept { return value != o.value; }
};

// id = FNV-1a("<ns>.<key>" [+ "#<overload>"]). Derived from the stable key, not
// the display name, so relabelling a function does not invalidate its identity.
FunctionId MakeFunctionId(std::string_view ns, std::string_view key,
                          std::string_view overload = {});

enum class ThreadRequirement : u8 {
    Any,          // safe from any thread
    OwnerThread,  // must run on the context's owning (ECS/renderer) thread
};

struct ApiParam {
    std::string name;
    ApiType type = ApiType::Void;
    std::string description;
    bool hasDefault = false;
    ApiValue defaultValue;
};

struct ApiFunctionDesc {
    FunctionId id;
    std::string key;          // stable identity key within the namespace
    std::string name;         // display label (may be relabelled freely)
    std::string ns;           // namespace / category root ("Transform")
    std::string category;     // node category ("Transform/Position")
    std::string description;
    std::vector<ApiParam> params;
    ApiType returnType = ApiType::Void;

    bool runtime = true;      // callable in a gameplay runtime
    bool editor = true;       // callable in the editor
    ThreadRequirement thread = ThreadRequirement::OwnerThread;
    u32 permissions = static_cast<u32>(Permission::None);
    bool deprecated = false;
    std::string deprecationNote;
    ApiVersion since{1, 0, 0};

    // The authoritative callable. Receives a completed, type-checked argument
    // list (missing trailing args filled from defaults) and the context.
    std::function<Result<ApiValue>(ApiContext&, std::span<const ApiValue>)> invoke;

    // Number of leading parameters that have no default (required args).
    usize RequiredArgCount() const;
};

// Fluent builder for a function descriptor.
class FunctionBuilder {
public:
    FunctionBuilder(std::string ns, std::string key);

    FunctionBuilder& Name(std::string name);
    FunctionBuilder& Category(std::string category);
    FunctionBuilder& Description(std::string description);
    FunctionBuilder& Param(std::string name, ApiType type, std::string description = {});
    FunctionBuilder& ParamDefault(std::string name, ApiType type, ApiValue def,
                                  std::string description = {});
    FunctionBuilder& Returns(ApiType type);
    FunctionBuilder& RuntimeOnly();
    FunctionBuilder& EditorOnly();
    FunctionBuilder& AnyThread();
    FunctionBuilder& Needs(Permission p);
    FunctionBuilder& Deprecated(std::string note);
    FunctionBuilder& Invoke(std::function<Result<ApiValue>(ApiContext&, std::span<const ApiValue>)> fn);

    ApiFunctionDesc Build();

private:
    ApiFunctionDesc m_desc;
};

class ApiRegistry {
public:
    // Registers a function. Fails on a missing callable, an empty key, or an id
    // collision (deterministic: the same key always produces the same id).
    Result<FunctionId> Register(ApiFunctionDesc desc);

    const ApiFunctionDesc* Find(FunctionId id) const;
    const ApiFunctionDesc* Find(std::string_view ns, std::string_view key) const;

    std::vector<const ApiFunctionDesc*> All() const;                         // registration order
    std::vector<const ApiFunctionDesc*> InNamespace(std::string_view ns) const;
    std::vector<const ApiFunctionDesc*> InCategory(std::string_view category) const;
    std::vector<std::string> Namespaces() const;

    usize Size() const noexcept { return m_order.size(); }
    u64 Revision() const noexcept { return m_revision; }

    // Fully-validated invocation: checks the function exists, the environment
    // and thread permit it, required permissions are held, the argument count
    // and types match (trailing defaults filled, Int<->Float coerced), then
    // runs the real registered callable.
    Result<ApiValue> Invoke(FunctionId id, ApiContext& ctx, std::span<const ApiValue> args) const;
    Result<ApiValue> Invoke(std::string_view ns, std::string_view key, ApiContext& ctx,
                            std::span<const ApiValue> args) const;

private:
    std::vector<ApiFunctionDesc> m_descs;
    std::unordered_map<u64, usize> m_byId;        // FunctionId.value -> index
    std::vector<usize> m_order;                   // registration order indices
    u64 m_revision = 0;
};

// The process-wide registry. Built-in engine functions are registered on first
// access (RegisterBuiltinApi), exactly as a future subsystem would register its
// own. Thread-safe for first-time initialization.
ApiRegistry& Registry();

// Registers every built-in engine API function into `registry`. Idempotent per
// registry. Returns the number of functions registered.
usize RegisterBuiltinApi(ApiRegistry& registry);

}  // namespace Luma::API
