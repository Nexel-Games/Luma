#include "Luma/API/Registration.h"

#include <mutex>
#include <utility>

namespace Luma::API {
namespace {

u64 Fnv1a(std::string_view s, u64 hash = 1469598103934665603ull) {
    for (char c : s) {
        hash ^= static_cast<u64>(static_cast<unsigned char>(c));
        hash *= 1099511628211ull;
    }
    return hash;
}

// An argument of `actual` type can satisfy a parameter of `expected` type.
bool TypesCompatible(ApiType expected, ApiType actual) {
    if (expected == ApiType::Void) return true;  // a Void parameter accepts any value
    if (expected == actual) return true;
    // Numeric widening/narrowing between Int and Float is allowed; the readers
    // coerce. Everything else must match exactly.
    if ((expected == ApiType::Int || expected == ApiType::Float) &&
        (actual == ApiType::Int || actual == ApiType::Float)) {
        return true;
    }
    return false;
}

}  // namespace

FunctionId MakeFunctionId(std::string_view ns, std::string_view key, std::string_view overload) {
    u64 h = Fnv1a(ns);
    h = Fnv1a(".", h);
    h = Fnv1a(key, h);
    if (!overload.empty()) {
        h = Fnv1a("#", h);
        h = Fnv1a(overload, h);
    }
    return FunctionId{h};
}

usize ApiFunctionDesc::RequiredArgCount() const {
    usize required = 0;
    for (const ApiParam& p : params) {
        if (p.hasDefault) break;  // defaults are trailing
        ++required;
    }
    return required;
}

// --- FunctionBuilder -------------------------------------------------------------

FunctionBuilder::FunctionBuilder(std::string ns, std::string key) {
    m_desc.ns = std::move(ns);
    m_desc.key = std::move(key);
    m_desc.name = m_desc.key;
    m_desc.category = m_desc.ns;
}

FunctionBuilder& FunctionBuilder::Name(std::string name) {
    m_desc.name = std::move(name);
    return *this;
}
FunctionBuilder& FunctionBuilder::Category(std::string category) {
    m_desc.category = std::move(category);
    return *this;
}
FunctionBuilder& FunctionBuilder::Description(std::string description) {
    m_desc.description = std::move(description);
    return *this;
}
FunctionBuilder& FunctionBuilder::Param(std::string name, ApiType type, std::string description) {
    m_desc.params.push_back(ApiParam{std::move(name), type, std::move(description), false, {}});
    return *this;
}
FunctionBuilder& FunctionBuilder::ParamDefault(std::string name, ApiType type, ApiValue def,
                                               std::string description) {
    m_desc.params.push_back(ApiParam{std::move(name), type, std::move(description), true, std::move(def)});
    return *this;
}
FunctionBuilder& FunctionBuilder::Returns(ApiType type) {
    m_desc.returnType = type;
    return *this;
}
FunctionBuilder& FunctionBuilder::RuntimeOnly() {
    m_desc.runtime = true;
    m_desc.editor = false;
    return *this;
}
FunctionBuilder& FunctionBuilder::EditorOnly() {
    m_desc.runtime = false;
    m_desc.editor = true;
    return *this;
}
FunctionBuilder& FunctionBuilder::AnyThread() {
    m_desc.thread = ThreadRequirement::Any;
    return *this;
}
FunctionBuilder& FunctionBuilder::Needs(Permission p) {
    m_desc.permissions |= static_cast<u32>(p);
    return *this;
}
FunctionBuilder& FunctionBuilder::Deprecated(std::string note) {
    m_desc.deprecated = true;
    m_desc.deprecationNote = std::move(note);
    return *this;
}
FunctionBuilder& FunctionBuilder::Invoke(
    std::function<Result<ApiValue>(ApiContext&, std::span<const ApiValue>)> fn) {
    m_desc.invoke = std::move(fn);
    return *this;
}

ApiFunctionDesc FunctionBuilder::Build() {
    m_desc.id = MakeFunctionId(m_desc.ns, m_desc.key);
    return std::move(m_desc);
}

// --- ApiRegistry -----------------------------------------------------------------

Result<FunctionId> ApiRegistry::Register(ApiFunctionDesc desc) {
    if (desc.key.empty() || desc.ns.empty()) {
        return Result<FunctionId>::Fail(Status::InvalidParameter,
                                        "API function needs a namespace and key");
    }
    if (!desc.invoke) {
        return Result<FunctionId>::Fail(Status::InvalidParameter,
                                        "API function '" + desc.ns + "." + desc.key +
                                            "' has no callable");
    }
    if (!desc.id.IsValid()) desc.id = MakeFunctionId(desc.ns, desc.key);
    if (m_byId.find(desc.id.value) != m_byId.end()) {
        return Result<FunctionId>::Fail(Status::AlreadyExists,
                                        "API function id collision for '" + desc.ns + "." +
                                            desc.key + "'");
    }
    const usize index = m_descs.size();
    m_byId.emplace(desc.id.value, index);
    const FunctionId id = desc.id;
    m_descs.push_back(std::move(desc));
    m_order.push_back(index);
    ++m_revision;
    return id;
}

const ApiFunctionDesc* ApiRegistry::Find(FunctionId id) const {
    auto it = m_byId.find(id.value);
    if (it == m_byId.end()) return nullptr;
    return &m_descs[it->second];
}

const ApiFunctionDesc* ApiRegistry::Find(std::string_view ns, std::string_view key) const {
    return Find(MakeFunctionId(ns, key));
}

std::vector<const ApiFunctionDesc*> ApiRegistry::All() const {
    std::vector<const ApiFunctionDesc*> out;
    out.reserve(m_order.size());
    for (usize index : m_order) out.push_back(&m_descs[index]);
    return out;
}

std::vector<const ApiFunctionDesc*> ApiRegistry::InNamespace(std::string_view ns) const {
    std::vector<const ApiFunctionDesc*> out;
    for (usize index : m_order) {
        if (m_descs[index].ns == ns) out.push_back(&m_descs[index]);
    }
    return out;
}

std::vector<const ApiFunctionDesc*> ApiRegistry::InCategory(std::string_view category) const {
    std::vector<const ApiFunctionDesc*> out;
    for (usize index : m_order) {
        if (m_descs[index].category == category) out.push_back(&m_descs[index]);
    }
    return out;
}

std::vector<std::string> ApiRegistry::Namespaces() const {
    std::vector<std::string> out;
    for (usize index : m_order) {
        const std::string& ns = m_descs[index].ns;
        bool found = false;
        for (const std::string& existing : out) {
            if (existing == ns) { found = true; break; }
        }
        if (!found) out.push_back(ns);
    }
    return out;
}

Result<ApiValue> ApiRegistry::Invoke(FunctionId id, ApiContext& ctx,
                                     std::span<const ApiValue> args) const {
    const ApiFunctionDesc* desc = Find(id);
    if (desc == nullptr) {
        return Result<ApiValue>::Fail(Status::NotFound, "No API function with that id");
    }

    // Execution environment.
    if (ctx.IsRuntime() && !desc->runtime) {
        return Result<ApiValue>::Fail(Status::UnsupportedOperation,
                                      "'" + desc->ns + "." + desc->key +
                                          "' is not available at runtime");
    }
    if (ctx.IsEditorScene() && !desc->editor) {
        return Result<ApiValue>::Fail(Status::UnsupportedOperation,
                                      "'" + desc->ns + "." + desc->key +
                                          "' is not available in the editor");
    }

    // Permissions: every required bit must be held by the context.
    for (u32 bit = 0; bit < 31; ++bit) {
        const u32 mask = 1u << bit;
        if ((desc->permissions & mask) == 0) continue;
        if (!ctx.HasPermission(static_cast<Permission>(mask))) {
            return Result<ApiValue>::Fail(Status::PermissionDenied,
                                          "'" + desc->ns + "." + desc->key +
                                              "' requires a permission the context lacks");
        }
    }

    // Thread ownership for mutations.
    if (desc->thread == ThreadRequirement::OwnerThread) {
        if (VoidResult t = ctx.RequireOwnerThread(); !t) {
            return Result<ApiValue>::Fail(t.GetError().status, t.GetError().message);
        }
    }

    // Argument arity.
    const usize required = desc->RequiredArgCount();
    if (args.size() < required || args.size() > desc->params.size()) {
        return Result<ApiValue>::Fail(Status::InvalidParameter,
                                      "'" + desc->ns + "." + desc->key + "' expected " +
                                          std::to_string(required) + ".." +
                                          std::to_string(desc->params.size()) + " args, got " +
                                          std::to_string(args.size()));
    }

    // Build the completed argument list (fill trailing defaults) and type-check.
    std::vector<ApiValue> completed;
    completed.reserve(desc->params.size());
    for (usize i = 0; i < desc->params.size(); ++i) {
        if (i < args.size()) {
            if (!TypesCompatible(desc->params[i].type, args[i].Type())) {
                return Result<ApiValue>::Fail(
                    Status::InvalidParameter,
                    "'" + desc->ns + "." + desc->key + "' parameter '" + desc->params[i].name +
                        "' expected " + ToString(desc->params[i].type) + ", got " +
                        ToString(args[i].Type()));
            }
            completed.push_back(args[i]);
        } else {
            completed.push_back(desc->params[i].defaultValue);
        }
    }

    return desc->invoke(ctx, completed);
}

Result<ApiValue> ApiRegistry::Invoke(std::string_view ns, std::string_view key, ApiContext& ctx,
                                     std::span<const ApiValue> args) const {
    return Invoke(MakeFunctionId(ns, key), ctx, args);
}

// --- global registry -------------------------------------------------------------

ApiRegistry& Registry() {
    static ApiRegistry registry;
    static std::once_flag once;
    std::call_once(once, [] { RegisterBuiltinApi(registry); });
    return registry;
}

}  // namespace Luma::API
