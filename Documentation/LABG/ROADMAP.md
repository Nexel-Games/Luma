# LABG delivery roadmap and node completion gate

## Completion gate

Before a new LABG node is exposed as implemented, it must have all of:

1. Registry metadata, icon/category/keywords, typed pins and property defaults.
2. Asset/document serialization and migrations where needed.
3. Editor node view, Details controls, drag/drop and compatible pin wiring.
4. Compiler validation with actionable diagnostics.
5. Runtime evaluation with per-instance mutable state where applicable.
6. Skeleton/asset validation and explicit failure behavior.
7. Focused automated tests, including an authoring-to-runtime path.
8. This catalog and authoring documentation updated in the same change.

Metadata-only nodes must not appear in the normal action palette.

## Next families, in dependency order

1. **General recursive pose evaluation** — unlock arbitrary nested blend trees
   and is the prerequisite for multi-way pose composition.
2. **Blend collections and inertialization** — Blend by Int/Enum, Random
   Player, multi-way blending, interruption policies, and pose history.
3. **Animation data systems** — sync groups, markers, curves, root motion,
   cached poses, linked graph interfaces, and safe recursion limits.
4. **Layered character animation** — additive poses, per-bone masks/profiles,
   slots/montages, notifies, pose snapshots, and mirroring.
5. **Component-space controls** — space conversion followed by Two Bone IK,
   FABRIK, CCDIK, Look At, and bone transforms/constraints.
6. **Secondary motion and physics** — only after deterministic update order,
   collision ownership, LOD behavior, and threading policy are designed.

## Reference policy

Unreal Engine source may be used to study feature semantics and authoring
expectations. Luma implementations must remain original and fit Luma's C++,
Vulkan, data-model, and runtime architecture. Unreal private code, generated
code, assets, and reflection dependencies are not copied.
