# XGraph Node Framework

## Separation of Definition vs. Instance

- **`NodeDefinition`** (`Engine/XGraph/include/Luma/XGraph/Core/XGraphNode.h`) describes immutable registered metadata: `nodeTypeId`, `displayName`, `category`, `description`, `iconId`, `headerColor`, `kind` (`Event`, `Action`, `Pure`, `Flow`, `Latent`, `GraphIntrinsic`), `phase`, `allowedContexts`, `inputPins`, `outputPins`, `properties`, `availability`, `threadPolicy`, `authorityPolicy`, `latencyPolicy`, and `missingDependencies`.
- **`NodeInstance`** represents a single node inside a `Graph`: unique `nodeId`, `ownerGraphId`, `position`, `size`, `inputs`, `outputs`, `properties`, `resolvedGenericTypes`, `enabled`, `compactMode`, `comment`, `breakpoint`, and `isUnresolved` / `unresolvedRawData` for unknown-node preservation.

## Instantiation & Duplication

`NodeFactory::CreateNode` and `NodeFactory::DuplicateNode` (`XGraphNodeFactory.h`) allocate unique `NodeId` and `PinId` values, instantiate variadic/dynamic pins, and populate default property values from `NodeDefinition`.
