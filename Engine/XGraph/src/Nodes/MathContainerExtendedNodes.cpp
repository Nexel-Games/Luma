#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cctype>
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

NodeExecutionResult Ok() {
    return {true, "", false, {}};
}

std::string ToLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string ToUpperStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

void RegisterMathContainerExtendedBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Scalar Math & Trig Extended ---
    bind("xg.scalar_math_and_trigonometry.inverse_square_root", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        if (v <= 0.0) { out["Result"] = RuntimeValue(0.0); out["Valid"] = RuntimeValue(false); }
        else { out["Result"] = RuntimeValue(1.0 / std::sqrt(v)); out["Valid"] = RuntimeValue(true); }
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.absolute", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::abs(GetIn(in, "Value").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.truncate", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(static_cast<i64>(std::trunc(GetIn(in, "Value").AsFloat())));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.fraction", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        out["Result"] = RuntimeValue(v - std::floor(v));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.inverse_lerp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 a = GetIn(in, "A").AsFloat(), b = GetIn(in, "B").AsFloat(), v = GetIn(in, "Value").AsFloat();
        if (std::abs(b - a) < 1e-12) { out["Alpha"] = RuntimeValue(0.0); out["Valid"] = RuntimeValue(false); }
        else { out["Alpha"] = RuntimeValue(std::clamp((v - a) / (b - a), 0.0, 1.0)); out["Valid"] = RuntimeValue(true); }
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.remap_range", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        f64 i0 = GetIn(in, "InMin").AsFloat(), i1 = GetIn(in, "InMax").AsFloat();
        f64 o0 = GetIn(in, "OutMin").AsFloat(), o1 = GetIn(in, "OutMax").AsFloat();
        f64 t = (std::abs(i1 - i0) < 1e-12) ? 0.0 : (v - i0) / (i1 - i0);
        out["Result"] = RuntimeValue(o0 + (o1 - o0) * t);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.smoothstep", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 lo = GetIn(in, "Low").AsFloat(), hi = GetIn(in, "High").AsFloat(), v = GetIn(in, "Value").AsFloat();
        f64 t = (std::abs(hi - lo) < 1e-12) ? 0.0 : std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
        out["Result"] = RuntimeValue(t * t * (3.0 - 2.0 * t));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.smootherstep", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 lo = GetIn(in, "Low").AsFloat(), hi = GetIn(in, "High").AsFloat(), v = GetIn(in, "Value").AsFloat();
        f64 t = (std::abs(hi - lo) < 1e-12) ? 0.0 : std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
        out["Result"] = RuntimeValue(t * t * t * (t * (t * 6.0 - 15.0) + 10.0));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.asin", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        bool ok = v >= -1.0 && v <= 1.0;
        out["Angle"] = RuntimeValue(ok ? std::asin(v) : 0.0);
        out["Valid"] = RuntimeValue(ok);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.acos", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        bool ok = v >= -1.0 && v <= 1.0;
        out["Angle"] = RuntimeValue(ok ? std::acos(v) : 0.0);
        out["Valid"] = RuntimeValue(ok);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.atan", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Angle"] = RuntimeValue(std::atan(GetIn(in, "Value").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.atan2", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Angle"] = RuntimeValue(std::atan2(GetIn(in, "Y").AsFloat(), GetIn(in, "X").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.exp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(std::exp(GetIn(in, "Value").AsFloat()));
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.log", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        out["Result"] = RuntimeValue(v > 0.0 ? std::log(v) : 0.0);
        out["Valid"] = RuntimeValue(v > 0.0);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.log10", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat();
        out["Result"] = RuntimeValue(v > 0.0 ? std::log10(v) : 0.0);
        out["Valid"] = RuntimeValue(v > 0.0);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.wrap", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 v = GetIn(in, "Value").AsFloat(), mn = GetIn(in, "Min").AsFloat(), mx = GetIn(in, "Max").AsFloat();
        f64 range = mx - mn;
        out["Result"] = RuntimeValue(range > 1e-12 ? (mn + std::fmod(std::fmod(v - mn, range) + range, range)) : mn);
        return Ok();
    });
    bind("xg.scalar_math_and_trigonometry.float_is_finite", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Finite"] = RuntimeValue(std::isfinite(GetIn(in, "Value").AsFloat()));
        return Ok();
    });

    // --- Vectors, Rotations & Transforms Extended ---
    bind("xg.vectors_rotations_and_transforms.vector_divide", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 s = GetIn(in, "Scalar").AsFloat();
        if (std::abs(s) < 1e-12) { out["Result"] = RuntimeValue(Math::Vec3{0, 0, 0}); out["Valid"] = RuntimeValue(false); }
        else { out["Result"] = RuntimeValue(GetIn(in, "Vector").AsVec3() * static_cast<f32>(1.0 / s)); out["Valid"] = RuntimeValue(true); }
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_length_squared", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 v = GetIn(in, "Value").AsVec3();
        out["Value"] = RuntimeValue(static_cast<f64>(Math::Dot(v, v)));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.normalize_vector", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 v = GetIn(in, "Value").AsVec3();
        f32 len = Math::Length(v);
        if (len < 1e-6f) { out["Unit"] = RuntimeValue(Math::Vec3{0, 0, 0}); out["Valid"] = RuntimeValue(false); }
        else { out["Unit"] = RuntimeValue(v * (1.0f / len)); out["Valid"] = RuntimeValue(true); }
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_project", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 a = GetIn(in, "A").AsVec3(), b = GetIn(in, "B").AsVec3();
        f32 bb = Math::Dot(b, b);
        if (bb < 1e-8f) { out["Result"] = RuntimeValue(Math::Vec3{0, 0, 0}); out["Valid"] = RuntimeValue(false); }
        else { out["Result"] = RuntimeValue(b * (Math::Dot(a, b) / bb)); out["Valid"] = RuntimeValue(true); }
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_reflect", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 d = GetIn(in, "Direction").AsVec3(), n = Math::Normalize(GetIn(in, "Normal").AsVec3());
        out["Result"] = RuntimeValue(d - n * (2.0f * Math::Dot(d, n)));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.vector_lerp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 a = GetIn(in, "A").AsVec3(), b = GetIn(in, "B").AsVec3();
        f32 t = static_cast<f32>(GetIn(in, "Alpha").AsFloat());
        out["Result"] = RuntimeValue(a + (b - a) * t);
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.make_rotator", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeValue r(Math::Vec3{static_cast<f32>(GetIn(in, "Pitch").AsFloat()),
                                  static_cast<f32>(GetIn(in, "Yaw").AsFloat()),
                                  static_cast<f32>(GetIn(in, "Roll").AsFloat())});
        r.typeId = "Rotator";
        out["Rotation"] = std::move(r);
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.break_rotator", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 r = GetIn(in, "Rotation").AsVec3();
        out["Pitch"] = RuntimeValue(static_cast<f64>(r.x));
        out["Yaw"] = RuntimeValue(static_cast<f64>(r.y));
        out["Roll"] = RuntimeValue(static_cast<f64>(r.z));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.quaternion_multiply", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsQuat() * GetIn(in, "B").AsQuat());
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.quaternion_slerp", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(Math::Slerp(GetIn(in, "A").AsQuat(), GetIn(in, "B").AsQuat(),
                                                 static_cast<f32>(GetIn(in, "Alpha").AsFloat())));
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.make_transform", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        API::TransformValue tr;
        tr.position = GetIn(in, "Position").AsVec3();
        tr.scale = GetIn(in, "Scale", RuntimeValue(Math::Vec3{1, 1, 1})).AsVec3();
        out["Value"] = RuntimeValue(tr);
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.break_transform", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        API::TransformValue tr = GetIn(in, "Value").AsTransform();
        out["Position"] = RuntimeValue(tr.position);
        out["Rotation"] = RuntimeValue(Math::Quat{0, 0, 0, 1});
        out["Scale"] = RuntimeValue(tr.scale);
        return Ok();
    });
    bind("xg.vectors_rotations_and_transforms.transform_position", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        API::TransformValue tr = GetIn(in, "Transform").AsTransform();
        Math::Vec3 p = GetIn(in, "Position").AsVec3();
        out["Result"] = RuntimeValue(tr.position + Math::Vec3{p.x * tr.scale.x, p.y * tr.scale.y, p.z * tr.scale.z});
        return Ok();
    });

    // --- Random, Noise & Easing Extended ---
    bind("xg.random_noise_curves_and_easing.random_integer", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
        i64 mn = GetIn(in, "Min").AsInt(0), mx = GetIn(in, "Max").AsInt(10);
        if (mn > mx) std::swap(mn, mx);
        std::uniform_int_distribution<i64> dist(mn, mx);
        out["Value"] = RuntimeValue(dist(rng));
        out["Next"] = RuntimeValue(static_cast<i64>(rng()));
        return Ok();
    });
    bind("xg.random_noise_curves_and_easing.random_float", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
        f64 mn = GetIn(in, "Min").AsFloat(0.0), mx = GetIn(in, "Max").AsFloat(1.0);
        if (mn > mx) std::swap(mn, mx);
        std::uniform_real_distribution<f64> dist(mn, mx);
        out["Value"] = RuntimeValue(dist(rng));
        out["Next"] = RuntimeValue(static_cast<i64>(rng()));
        return Ok();
    });
    bind("xg.random_noise_curves_and_easing.random_bool", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::mt19937_64 rng(static_cast<u64>(GetIn(in, "Stream").AsInt(1337)));
        f64 chance = std::clamp(GetIn(in, "Chance").AsFloat(0.5), 0.0, 1.0);
        std::uniform_real_distribution<f64> dist(0.0, 1.0);
        out["Value"] = RuntimeValue(dist(rng) < chance);
        out["Next"] = RuntimeValue(static_cast<i64>(rng()));
        return Ok();
    });
    bind("xg.random_noise_curves_and_easing.split_random_stream", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        u64 s = static_cast<u64>(GetIn(in, "Stream").AsInt(1337)) ^ (static_cast<u64>(GetIn(in, "Salt").AsInt(1)) * 0x9E3779B97F4A7C15ull);
        out["Fork"] = RuntimeValue(static_cast<i64>(s));
        return Ok();
    });
    bind("xg.random_noise_curves_and_easing.ease", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        f64 a = std::clamp(GetIn(in, "Alpha").AsFloat(0.0), 0.0, 1.0);
        f64 exp = std::max(0.01, GetIn(in, "Exponent").AsFloat(2.0));
        out["Value"] = RuntimeValue(std::pow(a, exp));
        return Ok();
    });

    // --- Text & String Operations Extended ---
    bind("xg.text_localization_and_formatting.append_strings", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "A").AsString() + GetIn(in, "B").AsString(), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.join_strings", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string sep = GetIn(in, "Separator").AsString();
        auto pv = GetIn(in, "Parts");
        std::string res;
        if (auto* arr = std::get_if<RuntimeArray>(&pv.data)) {
            for (usize i = 0; i < arr->size(); ++i) {
                if (i > 0) res += sep;
                res += (*arr)[i].AsString();
            }
        }
        out["Text"] = RuntimeValue(std::move(res), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.substring", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString();
        i64 start = std::max<i64>(0, GetIn(in, "Start").AsInt(0));
        i64 len = std::max<i64>(0, GetIn(in, "Length").AsInt(static_cast<i64>(s.size())));
        bool valid = static_cast<usize>(start) <= s.size();
        out["Result"] = RuntimeValue(valid ? s.substr(static_cast<usize>(start), static_cast<usize>(len)) : "", "String");
        out["Valid"] = RuntimeValue(valid);
        return Ok();
    });
    bind("xg.text_localization_and_formatting.find_substring", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString(), q = GetIn(in, "Query").AsString();
        auto pos = s.find(q);
        out["Index"] = RuntimeValue(pos == std::string::npos ? i64{-1} : static_cast<i64>(pos));
        out["Found"] = RuntimeValue(pos != std::string::npos);
        return Ok();
    });
    bind("xg.text_localization_and_formatting.replace_substring", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString(), f = GetIn(in, "Search").AsString(), r = GetIn(in, "Replacement").AsString();
        if (!f.empty()) {
            usize pos = 0;
            while ((pos = s.find(f, pos)) != std::string::npos) {
                s.replace(pos, f.size(), r);
                pos += r.size();
            }
        }
        out["Result"] = RuntimeValue(std::move(s), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.split_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString(), sep = GetIn(in, "Separator").AsString();
        RuntimeArray parts;
        if (sep.empty()) {
            parts.push_back(RuntimeValue(s, "String"));
        } else {
            usize start = 0, pos = 0;
            while ((pos = s.find(sep, start)) != std::string::npos) {
                if (pos > start) parts.push_back(RuntimeValue(s.substr(start, pos - start), "String"));
                start = pos + sep.size();
            }
            if (start < s.size()) parts.push_back(RuntimeValue(s.substr(start), "String"));
        }
        out["Parts"] = RuntimeValue(std::move(parts));
        return Ok();
    });
    bind("xg.text_localization_and_formatting.trim_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string s = GetIn(in, "Text").AsString();
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
        out["Result"] = RuntimeValue(std::move(s), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.uppercase", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(ToUpperStr(GetIn(in, "Text").AsString()), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.lowercase", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(ToLowerStr(GetIn(in, "Text").AsString()), "String");
        return Ok();
    });
    bind("xg.text_localization_and_formatting.starts_with", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "Text").AsString().starts_with(GetIn(in, "Prefix").AsString()));
        return Ok();
    });
    bind("xg.text_localization_and_formatting.ends_with", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "Text").AsString().ends_with(GetIn(in, "Suffix").AsString()));
        return Ok();
    });
    bind("xg.text_localization_and_formatting.contains", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Result"] = RuntimeValue(GetIn(in, "Text").AsString().find(GetIn(in, "Query").AsString()) != std::string::npos);
        return Ok();
    });
    bind("xg.text_localization_and_formatting.compare_strings", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        int cmp = GetIn(in, "A").AsString().compare(GetIn(in, "B").AsString());
        out["Order"] = RuntimeValue(i64(cmp < 0 ? -1 : (cmp > 0 ? 1 : 0)));
        return Ok();
    });
    bind("xg.text_localization_and_formatting.hash_string", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        out["Hash"] = RuntimeValue(static_cast<i64>(HashString64(GetIn(in, "Value").AsString())));
        return Ok();
    });

    // --- Containers Extended ---
    bind("xg.arrays_sets_maps_and_structs.array_set", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) arr = *e;
        i64 idx = GetIn(in, "Index").AsInt(-1);
        bool ok = idx >= 0 && static_cast<usize>(idx) < arr.size();
        if (ok) arr[static_cast<usize>(idx)] = GetIn(in, "Item");
        out["Updated"] = RuntimeValue(std::move(arr));
        out["Success"] = RuntimeValue(ok);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_insert", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) arr = *e;
        i64 idx = GetIn(in, "Index").AsInt(-1);
        bool ok = idx >= 0 && static_cast<usize>(idx) <= arr.size();
        if (ok) arr.insert(arr.begin() + idx, GetIn(in, "Item"));
        out["Updated"] = RuntimeValue(std::move(arr));
        out["Success"] = RuntimeValue(ok);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_remove_item", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) arr = *e;
        RuntimeValue target = GetIn(in, "Item");
        i64 removed = 0;
        for (auto it = arr.begin(); it != arr.end();) {
            if (it->Equals(target)) { it = arr.erase(it); ++removed; }
            else ++it;
        }
        out["Updated"] = RuntimeValue(std::move(arr));
        out["RemovedCount"] = RuntimeValue(removed);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_is_empty", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Array");
        auto* arr = std::get_if<RuntimeArray>(&v.data);
        out["Empty"] = RuntimeValue(!arr || arr->empty());
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_find", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Array");
        RuntimeValue item = GetIn(in, "Item");
        i64 foundIdx = -1;
        if (auto* arr = std::get_if<RuntimeArray>(&v.data)) {
            for (usize i = 0; i < arr->size(); ++i) {
                if ((*arr)[i].Equals(item)) { foundIdx = static_cast<i64>(i); break; }
            }
        }
        out["Index"] = RuntimeValue(foundIdx);
        out["Found"] = RuntimeValue(foundIdx >= 0);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_slice", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray slice;
        auto v = GetIn(in, "Array");
        if (auto* arr = std::get_if<RuntimeArray>(&v.data)) {
            usize first = static_cast<usize>(std::max<i64>(0, GetIn(in, "First").AsInt(0)));
            usize count = static_cast<usize>(std::max<i64>(0, GetIn(in, "Count").AsInt(0)));
            for (usize i = first; i < arr->size() && slice.size() < count; ++i) {
                slice.push_back((*arr)[i]);
            }
        }
        out["Slice"] = RuntimeValue(std::move(slice));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.array_reverse", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        auto v = GetIn(in, "Array");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) arr = *e;
        std::reverse(arr.begin(), arr.end());
        out["Reversed"] = RuntimeValue(std::move(arr));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.make_set", [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
        RuntimeArray setArr;
        for (const auto& p : node.inputs) {
            if (p.isExec) continue;
            RuntimeValue item = GetIn(in, p.name);
            bool dup = false;
            for (const auto& ex : setArr) if (ex.Equals(item)) { dup = true; break; }
            if (!dup) setArr.push_back(std::move(item));
        }
        out["Set"] = RuntimeValue(std::move(setArr), "Set");
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.set_add", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray setArr;
        auto v = GetIn(in, "Set");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) setArr = *e;
        RuntimeValue item = GetIn(in, "Item");
        bool exists = false;
        for (const auto& ex : setArr) if (ex.Equals(item)) { exists = true; break; }
        if (!exists) setArr.push_back(std::move(item));
        out["Updated"] = RuntimeValue(std::move(setArr), "Set");
        out["Added"] = RuntimeValue(!exists);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.set_remove", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray setArr;
        auto v = GetIn(in, "Set");
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) setArr = *e;
        RuntimeValue item = GetIn(in, "Item");
        bool removed = false;
        for (auto it = setArr.begin(); it != setArr.end(); ++it) {
            if (it->Equals(item)) { setArr.erase(it); removed = true; break; }
        }
        out["Updated"] = RuntimeValue(std::move(setArr), "Set");
        out["Removed"] = RuntimeValue(removed);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.set_contains", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Set");
        RuntimeValue item = GetIn(in, "Item");
        bool found = false;
        if (auto* e = std::get_if<RuntimeArray>(&v.data)) {
            for (const auto& ex : *e) if (ex.Equals(item)) { found = true; break; }
        }
        out["Contains"] = RuntimeValue(found);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.make_map", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Map"] = RuntimeValue(RuntimeMap{}, "Map");
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_get", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Map");
        RuntimeValue key = GetIn(in, "Key");
        bool found = false;
        if (auto* m = std::get_if<RuntimeMap>(&v.data)) {
            for (const auto& [k, val] : *m) {
                if (k.Equals(key)) { out["Value"] = val; found = true; break; }
            }
        }
        out["Found"] = RuntimeValue(found);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_set", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeMap m;
        auto v = GetIn(in, "Map");
        if (auto* e = std::get_if<RuntimeMap>(&v.data)) m = *e;
        RuntimeValue key = GetIn(in, "Key"), val = GetIn(in, "Value");
        bool replaced = false;
        for (auto& [k, existing] : m) {
            if (k.Equals(key)) { existing = val; replaced = true; break; }
        }
        if (!replaced) m.emplace_back(std::move(key), std::move(val));
        out["Updated"] = RuntimeValue(std::move(m), "Map");
        out["Replaced"] = RuntimeValue(replaced);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_remove", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeMap m;
        auto v = GetIn(in, "Map");
        if (auto* e = std::get_if<RuntimeMap>(&v.data)) m = *e;
        RuntimeValue key = GetIn(in, "Key");
        bool removed = false;
        for (auto it = m.begin(); it != m.end(); ++it) {
            if (it->first.Equals(key)) { m.erase(it); removed = true; break; }
        }
        out["Updated"] = RuntimeValue(std::move(m), "Map");
        out["Removed"] = RuntimeValue(removed);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_contains_key", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto v = GetIn(in, "Map");
        RuntimeValue key = GetIn(in, "Key");
        bool has = false;
        if (auto* m = std::get_if<RuntimeMap>(&v.data)) {
            for (const auto& [k, _] : *m) if (k.Equals(key)) { has = true; break; }
        }
        out["HasKey"] = RuntimeValue(has);
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_keys", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray keys;
        auto v = GetIn(in, "Map");
        if (auto* m = std::get_if<RuntimeMap>(&v.data)) {
            for (const auto& [k, _] : *m) keys.push_back(k);
        }
        out["Keys"] = RuntimeValue(std::move(keys));
        return Ok();
    });
    bind("xg.arrays_sets_maps_and_structs.map_values", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray vals;
        auto v = GetIn(in, "Map");
        if (auto* m = std::get_if<RuntimeMap>(&v.data)) {
            for (const auto& [_, val] : *m) vals.push_back(val);
        }
        out["Values"] = RuntimeValue(std::move(vals));
        return Ok();
    });
}

}  // namespace Luma::XGraph
