# Luma UI Framework

The Luma UI Framework is Luma Engine's retained-mode, asset-driven gameplay UI system. Runtime
code lives in `Engine/UI/Runtime`; editor authoring will live in a separate `Editor/CanvasEditor`
module so packaged games never link the editor.

Implementation is delivered in dependency order. The current verified milestone includes the UI
Core Foundation, versioned Canvas Assets and Canvas Actors, plus isolated runtime Canvas Instances
with generation-checked handles, explicit ownership cleanup, responsive retained-mode layout, and
native RHI rendering with runtime typography and foundational visual elements.

See [Architecture.md](Architecture.md) for actual engine integration points and
[ImplementationRoadmap.md](ImplementationRoadmap.md) for verified phase status.
