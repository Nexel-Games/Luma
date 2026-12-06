#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "Luma/Math/Math.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Quat.h"

namespace Luma::XGraph {

namespace {
using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

RuntimeValue GetIn(const Inputs& in, std::string_view key, RuntimeValue fallback = {}) {
    auto it = in.find(std::string(key));
    return it != in.end() ? it->second : std::move(fallback);
}

NodeExecutionResult Ok(std::string next = "") {
    return {true, std::move(next), false, {}};
}
}  // namespace

void RegisterMathContainerBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Scalar Math & Trigonometry ---
    bind("xg.scalar_math_and_trigonometry.add", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Value"] = RuntimeValue(GetIn(in, "A").AsFloat() + GetIn(in, "B").AsFloat());
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.subtract", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Value"] = RuntimeValue(GetIn(in, "A").AsFloat() - GetIn(in, "B").AsFloat());
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.multiply", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Value"] = RuntimeValue(GetIn(in, "A").AsFloat() * GetIn(in, "B").AsFloat());
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.divide", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 b = GetIn(in, "B").AsFloat();
        if (std::abs(b) < 1e-12) {
            out["Result"] = RuntimeValue(0.0);
            out["Value"] = RuntimeValue(0.0);
            out["Valid"] = RuntimeValue(false);
        } else {
            const RuntimeValue quotient = RuntimeValue(GetIn(in, "A").AsFloat() / b);
            out["Result"] = quotient;
            out["Value"] = quotient;
            out["Valid"] = RuntimeValue(true);
        }
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.modulo", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 b = GetIn(in, "B").AsFloat();
        const RuntimeValue remainder =
            RuntimeValue(std::abs(b) < 1e-12 ? 0.0 : std::fmod(GetIn(in, "A").AsFloat(), b));
        out["Result"] = remainder;
        out["Value"] = remainder;
        out["Valid"] = RuntimeValue(std::abs(b) >= 1e-12);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.power", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue result = RuntimeValue(std::pow(GetIn(in, "Base").AsFloat(), GetIn(in, "Exponent").AsFloat()));
        out["Result"] = result;
        out["Value"] = result;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.square_root", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        if (v < 0.0) {
            out["Result"] = RuntimeValue(0.0);
            out["Valid"] = RuntimeValue(false);
        } else {
            out["Result"] = RuntimeValue(std::sqrt(v));
            out["Valid"] = RuntimeValue(true);
        }
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.abs", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::abs(GetIn(in, "Value").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.negate", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(-GetIn(in, "Value").AsFloat());
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.sign", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        out["Result"] = RuntimeValue(i64(v > 0.0 ? 1 : (v < 0.0 ? -1 : 0)));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.floor", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(static_cast<i64>(std::floor(GetIn(in, "Value").AsFloat())));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.ceil", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(static_cast<i64>(std::ceil(GetIn(in, "Value").AsFloat())));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.round", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(static_cast<i64>(std::round(GetIn(in, "Value").AsFloat())));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.min", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::min(GetIn(in, "A").AsFloat(), GetIn(in, "B").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.max", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::max(GetIn(in, "A").AsFloat(), GetIn(in, "B").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.lerp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 a = GetIn(in, "A").AsFloat();
        f64 b = GetIn(in, "B").AsFloat();
        f64 t = GetIn(in, "Alpha").AsFloat();
        out["Result"] = RuntimeValue(a + (b - a) * t);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.sin", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue value = RuntimeValue(std::sin(GetIn(in, "Angle").AsFloat()));
        out["Result"] = value;
        out["Value"] = value;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.cos", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue value = RuntimeValue(std::cos(GetIn(in, "Angle").AsFloat()));
        out["Result"] = value;
        out["Value"] = value;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.tan", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue value = RuntimeValue(std::tan(GetIn(in, "Angle").AsFloat()));
        out["Result"] = value;
        out["Value"] = value;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.degrees_to_radians", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue radians =
            RuntimeValue(static_cast<f64>(Math::Radians(static_cast<f32>(GetIn(in, "Degrees").AsFloat()))));
        out["Radians"] = radians;
        out["Result"] = radians;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.radians_to_degrees", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue degrees =
            RuntimeValue(static_cast<f64>(Math::Degrees(static_cast<f32>(GetIn(in, "Radians").AsFloat()))));
        out["Degrees"] = degrees;
        out["Result"] = degrees;
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.is_nan", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::isnan(GetIn(in, "Value").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.is_finite", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::isfinite(GetIn(in, "Value").AsFloat()));
        return Ok();
    });

    // --- Vectors, Rotations & Transforms (Luma::Math) ---
    bind("xg.vectors_rotations_and_transforms.make_vector3", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        const RuntimeValue vector = RuntimeValue(Math::Vec3{
            static_cast<f32>(GetIn(in, "X").AsFloat()),
            static_cast<f32>(GetIn(in, "Y").AsFloat()),
            static_cast<f32>(GetIn(in, "Z").AsFloat())});
        out["Vector"] = vector;
        out["Value"] = vector;
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.break_vector3", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 v = GetIn(in, "Vector").AsVec3();
        out["X"] = RuntimeValue(static_cast<f64>(v.x));
        out["Y"] = RuntimeValue(static_cast<f64>(v.y));
        out["Z"] = RuntimeValue(static_cast<f64>(v.z));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_add", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsVec3() + GetIn(in, "B").AsVec3());
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_subtract", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsVec3() - GetIn(in, "B").AsVec3());
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_scale", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "Vector").AsVec3() * static_cast<f32>(GetIn(in, "Scale").AsFloat(1.0)));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_dot", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(static_cast<f64>(Math::Dot(GetIn(in, "A").AsVec3(), GetIn(in, "B").AsVec3())));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_cross", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(Math::Cross(GetIn(in, "A").AsVec3(), GetIn(in, "B").AsVec3()));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_length", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Length"] = RuntimeValue(static_cast<f64>(Math::Length(GetIn(in, "Value").AsVec3())));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_distance", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Distance"] = RuntimeValue(static_cast<f64>(Math::Distance(GetIn(in, "A").AsVec3(), GetIn(in, "B").AsVec3())));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_normalize", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 v = GetIn(in, "Vector").AsVec3();
        f32 len = Math::Length(v);
        if (len < 1e-6f) {
            out["Result"] = RuntimeValue(Math::Vec3{0, 0, 0});
            out["Valid"] = RuntimeValue(false);
        } else {
            out["Result"] = RuntimeValue(v * (1.0f / len));
            out["Valid"] = RuntimeValue(true);
        }
        return Ok();
    });

    // --- Strings & Text ---
    bind("xg.text_localization_and_formatting.append_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsString() + GetIn(in, "B").AsString(), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.string_length", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Length"] = RuntimeValue(static_cast<i64>(GetIn(in, "Text").AsString().size()));
        return Ok();
    });
    bind("xg.text_localization_and_formatting.contains_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Found"] = RuntimeValue(GetIn(in, "Text").AsString().find(GetIn(in, "Search").AsString()) != std::string::npos);
        return Ok();
    });

    // --- Arrays, Sets, Maps (pure value semantics per spec) ---
    bind("xg.arrays_sets_maps_and_structs.make_array", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        for (const auto& p : node.inputs) {
            if (!p.isExec) arr.push_back(GetIn(in, p.name));
        }
        out["Array"] = RuntimeValue(std::move(arr));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_length", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Array");
        auto* arr = std::get_if<RuntimeArray>(&v.data);
        out["Length"] = RuntimeValue(static_cast<i64>(arr ? arr->size() : 0));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_get", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Array");
        i64 idx = GetIn(in, "Index").AsInt(-1);
        auto* arr = std::get_if<RuntimeArray>(&v.data);
        if (arr && idx >= 0 && static_cast<usize>(idx) < arr->size()) {
            out["Item"] = (*arr)[static_cast<usize>(idx)];
            out["Valid"] = RuntimeValue(true);
            out["Found"] = RuntimeValue(true);
        } else {
            out["Item"] = RuntimeValue{};
            out["Valid"] = RuntimeValue(false);
            out["Found"] = RuntimeValue(false);
        }
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_add", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* existing = std::get_if<RuntimeArray>(&v.data)) arr = *existing;
        arr.push_back(GetIn(in, "Item"));
        out["Index"] = RuntimeValue(static_cast<i64>(arr.size() - 1));
        out["Updated"] = RuntimeValue(std::move(arr));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_remove_at", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* existing = std::get_if<RuntimeArray>(&v.data)) arr = *existing;
        i64 idx = GetIn(in, "Index").AsInt(-1);
        bool removed = false;
        if (idx >= 0 && static_cast<usize>(idx) < arr.size()) {
            arr.erase(arr.begin() + idx);
            removed = true;
        }
        out["Removed"] = RuntimeValue(removed);
        out["Updated"] = RuntimeValue(std::move(arr));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_contains", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Array");
        RuntimeValue item = GetIn(in, "Item");
        bool found = false;
        if (auto* arr = std::get_if<RuntimeArray>(&v.data)) {
            for (const auto& el : *arr) {
                if (el.Equals(item)) { found = true; break; }
            }
        }
        out["Found"] = RuntimeValue(found);
        out["Contains"] = RuntimeValue(found);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_clear", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        const RuntimeValue cleared = RuntimeValue(RuntimeArray{});
        out["Array"] = cleared;
        out["Empty"] = RuntimeValue(true);
        return Ok();
    });

    // --- Random Stream ---
    bind("xg.random_noise_curves_and_easing.make_random_stream", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        i64 seed = GetIn(in, "Seed").AsInt(1337);
        out["Stream"] = RuntimeValue(seed);
        return Ok();
    });
    bind("xg.random_noise_curves_and_easing.random_float_range", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        i64 seed = GetIn(in, "Stream").AsInt(1337);
        std::mt19937_64 rng(static_cast<u64>(seed));
        f64 mn = GetIn(in, "Min").AsFloat(0.0);
        f64 mx = GetIn(in, "Max").AsFloat(1.0);
        if (mn > mx) std::swap(mn, mx);
        std::uniform_real_distribution<f64> dist(mn, mx);
        out["Value"] = RuntimeValue(dist(rng));
        out["NextStream"] = RuntimeValue(static_cast<i64>(rng()));
        return Ok();
    });
}

}  // namespace Luma::XGraph
