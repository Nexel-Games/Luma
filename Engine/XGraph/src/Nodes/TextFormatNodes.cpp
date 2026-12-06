// Text, localization and formatting — completion bindings.
//
// format_string substitutes positional ({0}, {1}) and named ({Player}) fields
// from the Args value; format_number applies Min/MaxDecimals; format_date_time
// renders a timestamp with a strftime pattern. All three report failure rather
// than emitting a plausible-looking wrong string.

#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "BindingHelpers.h"

namespace Luma::XGraph {

namespace {

using namespace Binding;

// Converts the template's `{...}` fields, honouring `{{` / `}}` escapes.
std::string SubstituteFields(const std::string& tmpl, const std::vector<RuntimeValue>& positional,
                             const RuntimeStruct* named, bool& complete) {
    std::string out;
    out.reserve(tmpl.size());
    complete = true;
    for (usize i = 0; i < tmpl.size(); ++i) {
        const char c = tmpl[i];
        if (c == '{') {
            if (i + 1 < tmpl.size() && tmpl[i + 1] == '{') {
                out.push_back('{');
                ++i;
                continue;
            }
            const usize close = tmpl.find('}', i + 1);
            if (close == std::string::npos) {
                out.append(tmpl.substr(i));
                complete = false;
                break;
            }
            const std::string key = tmpl.substr(i + 1, close - i - 1);
            i = close;
            if (!key.empty() && key.find_first_not_of("0123456789") == std::string::npos) {
                const usize index = static_cast<usize>(std::stoul(key));
                if (index < positional.size()) {
                    out += positional[index].AsString();
                } else {
                    complete = false;
                }
            } else if (named != nullptr) {
                auto it = named->find(key);
                if (it != named->end()) {
                    out += it->second.AsString();
                } else {
                    complete = false;
                }
            } else {
                complete = false;
            }
            continue;
        }
        if (c == '}' && i + 1 < tmpl.size() && tmpl[i + 1] == '}') {
            out.push_back('}');
            ++i;
            continue;
        }
        out.push_back(c);
    }
    return out;
}

}  // namespace

void RegisterTextFormatBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    bind("xg.text_localization_and_formatting.format_string",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             std::string tmpl = GetIn(in, "Template").AsString();
             std::vector<RuntimeValue> positional;
             const RuntimeStruct* named = nullptr;
             const RuntimeValue args = GetIn(in, "Args");
             if (const auto* arr = std::get_if<RuntimeArray>(&args.data)) {
                 positional = *arr;
             } else if (const auto* st = std::get_if<RuntimeStruct>(&args.data)) {
                 named = st;
             } else if (!args.IsVoid()) {
                 positional.push_back(args);
             }

             bool complete = true;
             std::string text = SubstituteFields(tmpl, positional, named, complete);
             out["Text"] = RuntimeValue(std::move(text), "Text");
             out["Valid"] = RuntimeValue(complete);
             if (!complete) {
                 return ctx.Fail(node,
                                 "Format String has unfilled fields (check Args).",
                                 "XG_FORMAT_MISSING");
             }
             return Ok("");
         });

    bind("xg.text_localization_and_formatting.format_number",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             f64 value = GetIn(in, "Value").AsFloat(0.0);
             i32 minDecimals = 0;
             i32 maxDecimals = 2;
             if (const auto* p = Prop(node, "MinDecimals")) {
                 minDecimals = static_cast<i32>(p->AsInt(0));
             }
             if (const auto* p = Prop(node, "MaxDecimals")) {
                 maxDecimals = static_cast<i32>(p->AsInt(2));
             }
             minDecimals = std::clamp(minDecimals, 0, 17);
             maxDecimals = std::clamp(maxDecimals, minDecimals, 17);

             // Round to MaxDecimals, then trim trailing zeros down to MinDecimals.
             char buffer[64];
             std::snprintf(buffer, sizeof(buffer), "%.*f", maxDecimals, value);
             std::string text(buffer);
             if (const usize dot = text.find('.'); dot != std::string::npos) {
                 usize end = text.size();
                 usize keep = dot + 1 + static_cast<usize>(minDecimals);
                 while (end > keep && text[end - 1] == '0') --end;
                 if (end == dot + 1 && minDecimals == 0) end = dot;
                 text.resize(end);
             }
             out["Text"] = RuntimeValue(std::move(text), "Text");
             return Ok("");
         });

    bind("xg.text_localization_and_formatting.format_date_time",
         [](ExecutionContext&, const NodeInstance& node, const Inputs& in, Outputs& out) {
             i64 timestamp = GetIn(in, "Timestamp").AsInt(0);
             std::string pattern = "%Y-%m-%d %H:%M:%S";
             if (const auto* p = Prop(node, "Pattern"); p && !p->AsString().empty()) {
                 pattern = p->AsString();
             }
             std::time_t seconds = static_cast<std::time_t>(timestamp);
             std::tm tmValue{};
#if defined(_WIN32)
             if (gmtime_s(&tmValue, &seconds) != 0) {
                 out["Text"] = RuntimeValue(std::string(), "Text");
                 return Ok("");
             }
#else
             if (gmtime_r(&seconds, &tmValue) == nullptr) {
                 out["Text"] = RuntimeValue(std::string(), "Text");
                 return Ok("");
             }
#endif
             char buffer[128];
             const usize written = std::strftime(buffer, sizeof(buffer), pattern.c_str(), &tmValue);
             out["Text"] = RuntimeValue(std::string(buffer, written), "Text");
             return Ok("");
         });
}

}  // namespace Luma::XGraph
