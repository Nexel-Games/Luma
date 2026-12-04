# XGraph Serialization & Versioning

`GraphSerializer` (`Engine/XGraph/include/Luma/XGraph/Graph/XGraphSerializer.h`) serializes `XGraph::Graph` to/from `SerialValue` and JSON (`Luma::WriteJson` / `Luma::ParseJson`).

## Preserved Data
- `schemaVersion`, `graphId`, `name`, `context`
- `variables` (ID, name, type, public flag, default value)
- `functions` (ID, name, pure flag, subgraph ID)
- `nodes` (`nodeId`, `nodeTypeId`, `schemaVersion`, `position`, `size`, `enabled`, `compactMode`, `comment`, `inputs`, `outputs`, `properties`)
- `links` (`linkId`, `fromNode`, `fromPin`, `toNode`, `toPin`)
- `subgraphs` (recursive)

## Unknown Node Preservation
When loading a graph containing an unregistered `nodeTypeId`, `NodeFactory::CreateNode` creates an `isUnresolved = true` placeholder, preserves `unresolvedRawData`, emits an `XG_UNRESOLVED_NODE` warning, and `GraphSerializer::ToSerial` writes `unresolvedRawData` back losslessly on re-save.
