# XGraph Pin System

`PinDefinition` and `PinInstance` (`Engine/XGraph/include/Luma/XGraph/Core/XGraphPin.h`) model strongly-typed pins with:

- Stable `pinId`, `definitionId`, `name`, `displayName`, `direction` (`Input` / `Output`), `classification`, `typeId`, `resolvedTypeId`, `containerKind`, `genericParam`, `constraintGroup`, `defaultValue`, `isExec`, `isDynamic`, `allowMultipleLinks`, and `connectedLinkIds`.
- **Execution vs. Data Isolation**: `ConnectionValidator::CanConnect` enforces that `Exec` pins only connect to `Exec` pins and `Pose` pins only connect to `Pose` pins.
- **Wildcard Inference**: `NodeFactory::ResolveWildcardTypes` propagates concrete types across shared `genericParam` groups (`T`, `K`, `V`) on connect and resets them when links are broken.
- **Dynamic Pins**: `NodeFactory::AddDynamicPin` and `RemoveDynamicPin` support variadic nodes (`Sequence`, `Make Array`, `Select`, `Switch`) while preserving existing links on sibling pins.
