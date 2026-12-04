// Arrays, sets, maps and structs — completion bindings.
//
// Higher-order array nodes (sort/filter/map/reduce) invoke a real delegate: the
// delegate's function body is a subgraph and is executed per element through
// ExecutionContext::InvokeDelegate. Set operations use value equality; struct
// nodes operate on the engine's RuntimeStruct value.

#include <algorithm>
#include <string>
#include <vector>

#include "BindingHelpers.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

f64 NumericOf(const RuntimeValue& v) {
    if (const auto* i = std::get_if<i64>(&v.data)) return static_cast<f64>(*i);
    return v.AsFloat(0.0);
}

bool IsNumeric(const RuntimeValue& v) {
    return std::holds_alternative<i64>(v.data) || std::holds_alternative<f64>(v.data) ||
           std::holds_alternative<bool>(v.data);
}

// Default ordering used when no comparator delegate is connected.
bool DefaultLess(const RuntimeValue& a, const RuntimeValue& b) {
    if (IsNumeric(a) && IsNumeric(b)) return NumericOf(a) < NumericOf(b);
    return a.AsString() < b.AsString();
}

RuntimeStruct ToStruct(const RuntimeValue& v) {
    if (const auto* st = std::get_if<RuntimeStruct>(&v.data)) return *st;
    RuntimeStruct out;
    if (const auto* map = std::get_if<RuntimeMap>(&v.data)) {
        for (const auto& [key, value] : *map) {
            out[key.AsString()] = value;
        }
    }
    return out;
}

}  // namespace

void RegisterContainerBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.arrays_sets_maps_and_structs.array_sort",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const RuntimeValue arrayValue = GetIn(in, "Array");
             const auto* array = std::get_if<RuntimeArray>(&arrayValue.data);
             if (!array) {
                 out["Sorted"] = RuntimeValue(RuntimeArray{});
                 return Ok("");
             }
             bool ascending = true;
             if (const auto* p = Prop(node, "Order")) {
                 ascending = p->AsString() != "Descending" && p->AsString() != "descending";
             }
             const RuntimeValue comparator = GetIn(in, "Comparator");
             RuntimeArray sorted = *array;

             auto less = [&](const RuntimeValue& a, const RuntimeValue& b) -> bool {
                 if (ExecutionContext::IsDelegate(comparator)) {
                     std::vector<RuntimeValue> results;
                     if (ctx.InvokeDelegate(comparator, {a, b}, results) && !results.empty()) {
                         const RuntimeValue& r = results.front();
                         if (r.typeId == "Bool") return r.AsBool(false);
                         return NumericOf(r) < 0.0;
                     }
                 }
                 return DefaultLess(a, b);
             };

             if (ascending) {
                 std::stable_sort(sorted.begin(), sorted.end(), less);
             } else {
                 std::stable_sort(sorted.begin(), sorted.end(),
                                  [&](const RuntimeValue& a, const RuntimeValue& b) {
                                      return less(b, a);
                                  });
             }
             out["Sorted"] = RuntimeValue(std::move(sorted));
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.array_filter",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const RuntimeValue arrayValue = GetIn(in, "Array");
             const auto* array = std::get_if<RuntimeArray>(&arrayValue.data);
             const RuntimeValue predicate = GetIn(in, "Predicate");
             if (!array || !ExecutionContext::IsDelegate(predicate)) {
                 out["Filtered"] = RuntimeValue(RuntimeArray{});
                 out["Kept"] = RuntimeValue(static_cast<i64>(0));
                 return Ok("");
             }
             i64 maxElements = 100000;
             if (const auto* p = Prop(node, "MaxElements")) {
                 maxElements = p->AsInt(100000);
             }
             RuntimeArray filtered;
             for (usize i = 0; i < array->size(); ++i) {
                 std::vector<RuntimeValue> results;
                 if (!ctx.InvokeDelegate(predicate, {(*array)[i], RuntimeValue(static_cast<i64>(i))},
                                         results)) {
                     return ctx.Fail(node, "Array Filter predicate failed (see diagnostics).",
                                     "XG_DELEGATE_CALL");
                 }
                 if (!results.empty() && results.front().AsBool(false)) {
                     if (static_cast<i64>(filtered.size()) >= maxElements) {
                         return ctx.Fail(node, "Array Filter exceeded MaxElements.", "XG_FILTER_LIMIT");
                     }
                     filtered.push_back((*array)[i]);
                 }
             }
             out["Kept"] = RuntimeValue(static_cast<i64>(filtered.size()));
             out["Filtered"] = RuntimeValue(std::move(filtered));
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.array_map",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const RuntimeValue arrayValue = GetIn(in, "Array");
             const auto* array = std::get_if<RuntimeArray>(&arrayValue.data);
             const RuntimeValue mapper = GetIn(in, "Mapper");
             if (!array || !ExecutionContext::IsDelegate(mapper)) {
                 out["Result"] = RuntimeValue(RuntimeArray{});
                 return Ok("");
             }
             RuntimeArray mapped;
             mapped.reserve(array->size());
             for (usize i = 0; i < array->size(); ++i) {
                 std::vector<RuntimeValue> results;
                 if (!ctx.InvokeDelegate(mapper, {(*array)[i], RuntimeValue(static_cast<i64>(i))},
                                         results)) {
                     return ctx.Fail(node, "Array Map delegate failed (see diagnostics).",
                                     "XG_DELEGATE_CALL");
                 }
                 mapped.push_back(results.empty() ? RuntimeValue{} : results.front());
             }
             out["Result"] = RuntimeValue(std::move(mapped));
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.array_reduce",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             const RuntimeValue arrayValue = GetIn(in, "Array");
             const auto* array = std::get_if<RuntimeArray>(&arrayValue.data);
             const RuntimeValue reducer = GetIn(in, "Reducer");
             RuntimeValue accumulator = GetIn(in, "Seed");
             if (!array || !ExecutionContext::IsDelegate(reducer)) {
                 out["Result"] = accumulator;
                 return Ok("");
             }
             for (usize i = 0; i < array->size(); ++i) {
                 std::vector<RuntimeValue> results;
                 if (!ctx.InvokeDelegate(reducer,
                                         {accumulator, (*array)[i], RuntimeValue(static_cast<i64>(i))},
                                         results)) {
                     return ctx.Fail(node, "Array Reduce delegate failed (see diagnostics).",
                                     "XG_DELEGATE_CALL");
                 }
                 if (!results.empty()) accumulator = results.front();
             }
             out["Result"] = accumulator;
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.set_union",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             const RuntimeValue aValue = GetIn(in, "A");
             const RuntimeValue bValue = GetIn(in, "B");
             const auto* a = std::get_if<RuntimeArray>(&aValue.data);
             const auto* b = std::get_if<RuntimeArray>(&bValue.data);
             RuntimeArray result = a ? *a : RuntimeArray{};
             if (b) {
                 for (const RuntimeValue& candidate : *b) {
                     const bool present = std::any_of(result.begin(), result.end(),
                                                     [&](const RuntimeValue& existing) {
                                                         return existing.Equals(candidate);
                                                     });
                     if (!present) result.push_back(candidate);
                 }
             }
             out["Result"] = RuntimeValue(std::move(result));
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.set_intersection",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             const RuntimeValue aValue = GetIn(in, "A");
             const RuntimeValue bValue = GetIn(in, "B");
             const auto* a = std::get_if<RuntimeArray>(&aValue.data);
             const auto* b = std::get_if<RuntimeArray>(&bValue.data);
             RuntimeArray result;
             if (a && b) {
                 for (const RuntimeValue& candidate : *a) {
                     const bool present = std::any_of(b->begin(), b->end(),
                                                     [&](const RuntimeValue& other) {
                                                         return other.Equals(candidate);
                                                     });
                     if (!present) continue;
                     const bool alreadyAdded = std::any_of(result.begin(), result.end(),
                                                          [&](const RuntimeValue& existing) {
                                                              return existing.Equals(candidate);
                                                          });
                     if (!alreadyAdded) result.push_back(candidate);
                 }
             }
             out["Result"] = RuntimeValue(std::move(result));
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.make_struct",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             RuntimeStruct fields = ToStruct(GetIn(in, "Fields"));
             out["Value"] = RuntimeValue(std::move(fields), "Struct");
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.break_struct",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             const RuntimeValue value = GetIn(in, "Value");
             out["Fields"] = RuntimeValue(ToStruct(value), "Struct");
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.set_struct_members",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             RuntimeStruct updated = ToStruct(GetIn(in, "Value"));
             const RuntimeStruct changed = ToStruct(GetIn(in, "Changed"));
             for (const auto& [key, value] : changed) {
                 updated[key] = value;
             }
             out["Updated"] = RuntimeValue(std::move(updated), "Struct");
             return Ok("");
         });

    bind("xg.arrays_sets_maps_and_structs.equal_struct",
         [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
             const RuntimeStruct a = ToStruct(GetIn(in, "A"));
             const RuntimeStruct b = ToStruct(GetIn(in, "B"));
             bool equal = a.size() == b.size();
             if (equal) {
                 for (const auto& [key, value] : a) {
                     auto it = b.find(key);
                     if (it == b.end() || !it->second.Equals(value)) {
                         equal = false;
                         break;
                     }
                 }
             }
             out["Equal"] = RuntimeValue(equal);
             return Ok("");
         });
}

}  // namespace Luma::XGraph
