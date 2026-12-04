#!/usr/bin/env python3
"""
Generates Engine/XGraph/src/Nodes/GeneratedRegistryCatalog.cpp from
docs/XGRAPH/Luma_XGraph_Node_Registry.json so all 702 node definitions are
compiled directly into LumaXGraph without requiring external JSON files at runtime.
"""
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
JSON_PATH = os.path.join(ROOT, "docs", "XGRAPH", "Luma_XGraph_Node_Registry.json")
OUT_CPP = os.path.join(ROOT, "Engine", "XGraph", "src", "Nodes", "GeneratedRegistryCatalog.cpp")


def c_str(s: str) -> str:
    s = s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\r", "")
    return f'"{s}"'


def split_semicolon(s: str):
    if not s or s.strip() in ("—", "-", ""):
        return []
    return [x.strip() for x in s.split(";") if x.strip()]


def infer_unit(type_str: str) -> str:
    t = type_str.strip()
    if t == "Seconds":
        return "s"
    if t == "Degrees":
        return "deg"
    if t == "Radians":
        return "rad"
    if t == "Hz":
        return "Hz"
    return ""


def parse_default_serial(val_str: str, type_str: str) -> str:
    v = val_str.strip()
    t = type_str.strip()
    if t == "Bool":
        if v.lower() == "true":
            return "SerialValue(true)"
        if v.lower() == "false":
            return "SerialValue(false)"
    if t in ("Int32", "Int64", "Byte"):
        try:
            return f"SerialValue(static_cast<i64>({int(v)}))"
        except ValueError:
            pass
    if t in ("Float", "Double", "Seconds", "Degrees", "Radians", "Hz"):
        try:
            return f"SerialValue(static_cast<f64>({float(v)}))"
        except ValueError:
            pass
    if v.startswith("'") and v.endswith("'") and len(v) >= 2:
        v = v[1:-1]
    return f"SerialValue(std::string({c_str(v)}))"


def infer_missing_deps(category: str, node_id: str) -> list[str]:
    cat = category.lower()
    if "lumenite" in cat:
        return ["LumeniteGI"]
    if "network" in cat:
        return ["LumaNetworking"]
    if "cinematic" in cat:
        return ["LumaSequencer"]
    if "procedural" in cat:
        return ["LumaProceduralGen"]
    if "navigation" in cat:
        return ["LumaNavigation"]
    if "ai controllers" in cat:
        return ["LumaAI"]
    if "luma vfx" in cat:
        return ["LumaVFX"]
    if "save games" in cat:
        return ["LumaSaveGame"]
    if "lua" in node_id or "python" in node_id:
        return ["LumaScriptingBridge"]
    return []


def parse_pins(raw: str, direction: str, kind: str):
    items = split_semicolon(raw)
    pins = []
    has_exec = False
    for idx, item in enumerate(items):
        if ":" in item:
            pname, ptype = item.split(":", 1)
            pname = pname.strip()
            ptype = ptype.strip()
        else:
            pname = item.strip()
            ptype = "Any"

        is_variadic = "[N]" in pname or "[N]" in ptype
        clean_name = pname.replace("[N]", "").strip()
        clean_type = ptype.replace("[N]", "").strip()
        is_exec = (clean_type == "Exec")
        if is_exec:
            has_exec = True

        pins.append({
            "id": re.sub(r"[^a-zA-Z0-9_]", "_", clean_name.lower()).strip("_") or f"pin_{idx}",
            "name": clean_name,
            "raw_type": clean_type,
            "is_exec": is_exec,
            "is_variadic": is_variadic,
        })

    # Per Section 2 of spec:
    # A / action: Implicit In:Exec -> Then:Exec unless explicit Exec pins exist.
    # D / latent: Implicit In:Exec unless explicit Exec input exists.
    if kind == "A":
        if direction == "input" and not has_exec:
            pins.insert(0, {"id": "in", "name": "In", "raw_type": "Exec", "is_exec": True, "is_variadic": False})
        elif direction == "output" and not has_exec:
            pins.insert(0, {"id": "then", "name": "Then", "raw_type": "Exec", "is_exec": True, "is_variadic": False})
    elif kind == "D":
        if direction == "input" and not has_exec:
            pins.insert(0, {"id": "in", "name": "In", "raw_type": "Exec", "is_exec": True, "is_variadic": False})

    return pins


def main():
    with open(JSON_PATH, encoding="utf-8") as f:
        data = json.load(f)

    nodes = data["nodes"]
    os.makedirs(os.path.dirname(OUT_CPP), exist_ok=True)

    lines = []
    lines.append("// AUTO-GENERATED from docs/XGRAPH/Luma_XGraph_Node_Registry.json")
    lines.append("// Do not edit manually; run Scripts/GenerateXGraphCatalog.py to regenerate.")
    lines.append('#include "Luma/XGraph/Nodes/BuiltinNodes.h"')
    lines.append('#include "Luma/XGraph/Types/TypeRegistry.h"')
    lines.append("")
    lines.append("namespace Luma::XGraph {")
    lines.append("")
    lines.append("namespace {")
    lines.append("")
    lines.append("struct RawPinSpec {")
    lines.append("    const char* id;")
    lines.append("    const char* name;")
    lines.append("    const char* rawType;")
    lines.append("    bool isExec;")
    lines.append("    bool isVariadic;")
    lines.append("};")
    lines.append("")
    lines.append("struct RawPropSpec {")
    lines.append("    const char* id;")
    lines.append("    const char* name;")
    lines.append("    const char* typeStr;")
    lines.append("    const char* defaultStr;")
    lines.append("};")
    lines.append("")
    lines.append("PinDefinition BuildPin(const RawPinSpec& p, PinDirection dir, u32 order) {")
    lines.append("    PinDefinition def;")
    lines.append("    def.id = p.id;")
    lines.append("    def.name = p.name;")
    lines.append("    def.displayName = p.name;")
    lines.append("    def.direction = dir;")
    lines.append("    def.displayOrder = order;")
    lines.append("    def.isExec = p.isExec;")
    lines.append("    def.isVariadic = p.isVariadic;")
    lines.append("    def.isDynamic = p.isVariadic;")
    lines.append("    if (p.isExec) {")
    lines.append("        def.classification = PinClassification::Execution;")
    lines.append("        def.typeId = \"Exec\";")
    lines.append("        def.allowMultipleLinks = (dir == PinDirection::Input);")
    lines.append("    } else {")
    lines.append("        auto parsed = TypeRegistry::ParseTypeString(p.rawType);")
    lines.append("        def.typeId = parsed.baseTypeId;")
    lines.append("        def.containerKind = parsed.containerKind;")
    lines.append("        def.keyTypeId = parsed.keyTypeId;")
    lines.append("        def.genericParam = parsed.genericParam;")
    lines.append("        def.isOptional = parsed.isOptional;")
    lines.append("        def.allowMultipleLinks = (dir == PinDirection::Output);")
    lines.append("        if (!parsed.genericParam.empty()) {")
    lines.append("            def.classification = PinClassification::Wildcard;")
    lines.append("            def.constraintGroup = parsed.genericParam;")
    lines.append("            def.typeConstraint = (parsed.genericParam == \"Number\") ? TypeConstraint::Numeric : TypeConstraint::Any;")
    lines.append("        } else if (parsed.containerKind != ContainerKind::None) {")
    lines.append("            def.classification = PinClassification::Container;")
    lines.append("        } else if (def.typeId.ends_with(\"Ref\")) {")
    lines.append("            def.classification = PinClassification::ObjectRef;")
    lines.append("        } else {")
    lines.append("            def.classification = PinClassification::Data;")
    lines.append("        }")
    lines.append("    }")
    lines.append("    return def;")
    lines.append("}")
    lines.append("")
    lines.append("PropertyDescriptor BuildProp(const RawPropSpec& pr) {")
    lines.append("    PropertyDescriptor pd;")
    lines.append("    pd.id = pr.id;")
    lines.append("    pd.displayName = pr.name;")
    lines.append("    pd.typeId = pr.typeStr;")
    lines.append("    if (std::string_view(pr.typeStr) == \"Seconds\") pd.unitLabel = \"s\";")
    lines.append("    else if (std::string_view(pr.typeStr) == \"Degrees\") pd.unitLabel = \"deg\";")
    lines.append("    else if (std::string_view(pr.typeStr) == \"Radians\") pd.unitLabel = \"rad\";")
    lines.append("    else if (std::string_view(pr.typeStr) == \"Hz\") pd.unitLabel = \"Hz\";")
    lines.append("    std::string_view dv(pr.defaultStr);")
    lines.append("    if (!dv.empty()) {")
    lines.append("        if (dv == \"true\") pd.defaultValue = SerialValue(true);")
    lines.append("        else if (dv == \"false\") pd.defaultValue = SerialValue(false);")
    lines.append("        else pd.defaultValue = SerialValue(std::string(dv));")
    lines.append("    }")
    lines.append("    return pd;")
    lines.append("}")
    lines.append("")
    lines.append("}  // namespace")
    lines.append("")

    # Split into batches of 100 nodes per helper function to keep MSVC compile times fast
    batch_size = 100
    num_batches = (len(nodes) + batch_size - 1) // batch_size

    for b in range(num_batches):
        start = b * batch_size
        end = min(start + batch_size, len(nodes))
        lines.append(f"static void RegisterCatalogBatch_{b}(NodeRegistry& registry) {{")
        for idx in range(start, end):
            n = nodes[idx]
            nid = n["nodeTypeId"]
            name = n["name"]
            purpose = n["purpose"]
            cat = n["category"]
            phase = n["phase"]
            ctx = n["context"]
            kind = n["kind"]
            icon = n["iconId"]

            in_pins = parse_pins(n.get("inputs", ""), "input", kind)
            out_pins = parse_pins(n.get("outputs", ""), "output", kind)
            props_raw = split_semicolon(n.get("properties", ""))
            missing_deps = infer_missing_deps(cat, nid)

            lines.append("    {")
            lines.append("        NodeDefinition d;")
            lines.append(f"        d.nodeTypeId = {c_str(nid)};")
            lines.append(f"        d.displayName = {c_str(name)};")
            lines.append(f"        d.internalName = {c_str(nid)};")
            lines.append(f"        d.category = {c_str(cat)};")
            lines.append(f"        d.description = {c_str(purpose)};")
            lines.append(f"        d.tooltip = {c_str(purpose)};")
            lines.append(f"        d.iconId = {c_str(icon)};")
            lines.append(f"        d.kind = ParseNodeKind({c_str(kind)});")
            lines.append(f"        d.phase = ParseExecutionPhase({c_str(phase)});")
            lines.append(f"        d.allowedContexts = ParseGraphContextMask({c_str(ctx)});")
            lines.append("        d.headerColor = HeaderColorForNodeKind(d.kind, d.category);")
            lines.append("        d.keywords = {d.displayName, d.category, d.nodeTypeId};")
            if kind == "D":
                lines.append("        d.latencyPolicy = LatencyPolicy::Latent;")
            if missing_deps:
                lines.append("        d.availability = ImplementationStatus::ApiPending;")
                deps_lit = ", ".join(c_str(x) for x in missing_deps)
                lines.append(f"        d.missingDependencies = {{{deps_lit}}};")
            else:
                lines.append("        d.availability = ImplementationStatus::EditorReady;")

            # Dynamic pin support detection
            if any(p["is_variadic"] for p in out_pins):
                vp = next(p for p in out_pins if p["is_variadic"])
                lines.append("        d.supportsDynamicOutputPins = true;")
                lines.append(f"        d.dynamicPinPrefix = {c_str(vp['name'])};")
                lines.append(f"        d.dynamicPinTypeId = {c_str(vp['raw_type'])};")
                lines.append(f"        d.dynamicPinIsExec = {'true' if vp['is_exec'] else 'false'};")
            if any(p["is_variadic"] for p in in_pins):
                vp = next(p for p in in_pins if p["is_variadic"])
                lines.append("        d.supportsDynamicInputPins = true;")
                lines.append(f"        d.dynamicPinPrefix = {c_str(vp['name'])};")
                lines.append(f"        d.dynamicPinTypeId = {c_str(vp['raw_type'])};")
                lines.append(f"        d.dynamicPinIsExec = {'true' if vp['is_exec'] else 'false'};")

            for p_i, p in enumerate(in_pins):
                lines.append(
                    f"        d.inputPins.push_back(BuildPin({{{c_str(p['id'])}, {c_str(p['name'])}, {c_str(p['raw_type'])}, "
                    f"{'true' if p['is_exec'] else 'false'}, {'true' if p['is_variadic'] else 'false'}}}, PinDirection::Input, {p_i}));"
                )
            for p_i, p in enumerate(out_pins):
                lines.append(
                    f"        d.outputPins.push_back(BuildPin({{{c_str(p['id'])}, {c_str(p['name'])}, {c_str(p['raw_type'])}, "
                    f"{'true' if p['is_exec'] else 'false'}, {'true' if p['is_variadic'] else 'false'}}}, PinDirection::Output, {p_i}));"
                )
            for pr in props_raw:
                if ":" in pr:
                    pr_name, rest = pr.split(":", 1)
                    if "=" in rest:
                        pr_type, pr_def = rest.split("=", 1)
                    else:
                        pr_type, pr_def = rest, ""
                else:
                    pr_name, pr_type, pr_def = pr, "String", ""
                pr_name = pr_name.strip()
                pr_type = pr_type.strip()
                pr_def = pr_def.strip()
                if pr_def.startswith("'") and pr_def.endswith("'") and len(pr_def) >= 2:
                    pr_def = pr_def[1:-1]
                pr_id = re.sub(r"[^a-zA-Z0-9_]", "_", pr_name.lower()).strip("_") or "prop"
                lines.append(
                    f"        d.properties.push_back(BuildProp({{{c_str(pr_id)}, {c_str(pr_name)}, {c_str(pr_type)}, {c_str(pr_def)}}}));"
                )

            lines.append('        registry.RegisterNodeDefinition(std::move(d), "XGraphCatalog");')
            lines.append("    }")
        lines.append("}")
        lines.append("")

    lines.append("void RegisterBuiltinNodeCatalog(NodeRegistry& registry) {")
    for b in range(num_batches):
        lines.append(f"    RegisterCatalogBatch_{b}(registry);")
    lines.append("}")
    lines.append("")
    lines.append("}  // namespace Luma::XGraph")

    with open(OUT_CPP, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

    print(f"Generated {OUT_CPP} with {len(nodes)} nodes in {num_batches} batches.")


if __name__ == "__main__":
    main()
