"""Audit which catalog XGraph nodes have a compiled runtime binding.

Cross-references docs/XGRAPH/Luma_XGraph_Node_Registry.json against every
node id string that appears in Engine/XGraph/src/Nodes/*.cpp and
Engine/XGraph/src/Bindings/*.cpp. Writes a grouped report of unbound nodes
(with pin schemas) to Scripts/xgraph_unbound_report.txt.
"""

import json
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
REGISTRY = ROOT / "docs/XGRAPH/Luma_XGraph_Node_Registry.json"
SRC_DIRS = [ROOT / "Engine/XGraph/src/Nodes", ROOT / "Engine/XGraph/src/Bindings"]
OUT = ROOT / "Scripts/xgraph_unbound_report.txt"


def load_registry():
    data = json.loads(REGISTRY.read_text(encoding="utf-8"))
    nodes = data.get("nodes")
    if nodes is None:
        raise SystemExit("registry JSON has no 'nodes' array")
    return data, nodes


BIND_CALL = re.compile(
    r'(?:RegisterRuntimeBinding|\bbind)\s*\(\s*"((?:xg|XG)\.[A-Za-z0-9_.]+)"'
)
ID_LITERAL = re.compile(r'"((?:xg|XG)\.[A-Za-z0-9_.]+)"')


def binding_sources():
    for d in SRC_DIRS:
        for f in d.glob("*.cpp"):
            # GeneratedRegistryCatalog.cpp only registers definitions; a
            # definition must never count as a runtime binding.
            if f.name != "GeneratedRegistryCatalog.cpp":
                yield f


def bound_ids():
    """Node ids referenced by binding code (direct bind() or table-driven loops)."""
    ids = set()
    for f in binding_sources():
        ids.update(ID_LITERAL.findall(f.read_text(encoding="utf-8", errors="ignore")))
    return ids


def direct_bind_ids():
    ids = set()
    for f in binding_sources():
        ids.update(BIND_CALL.findall(f.read_text(encoding="utf-8", errors="ignore")))
    return ids


# Categories whose nodes are gated on an engine subsystem that does not exist
# yet (see docs/XGRAPH/XGraph_Missing_Engine_APIs.md). They stay ApiPending.
API_PENDING_CATEGORIES = {
    "AI controllers, behavior and perception",
    "Navigation and paths",
    "Networking, replication and RPC",
    "Network events",
    "Water bodies and buoyancy",
    "Procedural generation, biomes and splines",
    "Cinematics and sequence playback",
    "Save games, persistence and settings",
    "C++, Lua and Python API bridges",
    "Luma VFX runtime particle control",
    "Lighting and Lumenite GI",
}


def parse_pins(spec):
    """Registry pins are 'Name:Type; Name:Type' strings; normalize to dicts."""
    if not spec:
        return []
    if isinstance(spec, list):
        return spec
    pins = []
    for chunk in str(spec).split(";"):
        chunk = chunk.strip()
        if not chunk:
            continue
        name, _, typ = chunk.partition(":")
        pins.append({"name": name.strip(), "type": typ.strip() or "?"})
    return pins


def parse_properties(spec):
    if not spec or isinstance(spec, list):
        return spec or []
    props = []
    for chunk in str(spec).split(";"):
        chunk = chunk.strip()
        if not chunk:
            continue
        name, _, rest = chunk.partition(":")
        props.append(f"{name.strip()}:{rest.strip()}")
    return props


def fmt_pins(pins, direction):
    out = []
    for p in parse_pins(pins):
        name = p.get("name") or p.get("id") or "?"
        typ = p.get("type") or p.get("typeId") or "?"
        out.append(f"{direction}:{name}:{typ}")
    return out


def main():
    data, nodes = load_registry()
    bound = bound_ids()

    by_cat = {}
    total_unbound = 0
    total_pending = 0
    for n in nodes:
        nid = n.get("nodeTypeId") or n.get("id")
        if not nid:
            continue
        status = (n.get("availability") or n.get("status") or "").lower()
        deps = n.get("missingDependencies") or []
        if nid in bound:
            continue
        if (status in ("apipending", "api_pending") or deps
                or n.get("category") in API_PENDING_CATEGORIES):
            total_pending += 1
            continue
        total_unbound += 1
        by_cat.setdefault(n.get("category", "?"), []).append(n)

    lines = [
        f"Catalog nodes: {len(nodes)}",
        f"Bound: {len(nodes) - total_unbound - total_pending}",
        f"Unbound (bindable): {total_unbound}",
        f"ApiPending (skipped): {total_pending}",
        "",
    ]
    for cat in sorted(by_cat):
        lines.append(f"### {cat} ({len(by_cat[cat])})")
        for n in by_cat[cat]:
            nid = n.get("nodeTypeId") or n.get("id")
            props = parse_properties(n.get("properties"))
            prop_txt = ", ".join(
                (
                    f"{p.get('id') or p.get('name')}:{p.get('type') or p.get('typeId')}"
                    if isinstance(p, dict)
                    else str(p)
                )
                for p in props
            )
            lines.append(f"- {nid}  [{n.get('kind', '?')}] {n.get('displayName', '')}")
            pins = (fmt_pins(n.get("inputs"), "in")
                    + fmt_pins(n.get("outputs"), "out"))
            if pins:
                lines.append("    " + " | ".join(pins))
            if prop_txt:
                lines.append(f"    props: {prop_txt}")
        lines.append("")

    OUT.write_text("\n".join(lines), encoding="utf-8")
    print("\n".join(lines[:6]))
    print(f"report -> {OUT}")


if __name__ == "__main__":
    main()
