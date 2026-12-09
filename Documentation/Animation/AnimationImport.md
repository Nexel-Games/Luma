# Animation Import

Animation clip import is part of the model import pipeline. The importer
inspects the source model, plans skeleton and clip assets, and writes the
selected clip against a target skeleton.

**Status: Partial.** The source supports animation clip and skeleton asset
creation, including selecting an existing skeleton for separately imported
clips. The full external-format, reimport, dependency, portability and
packaged-runtime matrix has not been established.

## Import a model containing animation

1. Start the model import flow from the Content Browser and select the source
   model file.
2. Review the imported scene tree. Enable the animation clip nodes you intend
   to import; the Import dialog groups these under **Animation Clips**.
3. In the **Animations** settings, leave **Import Animation Clips** enabled.
4. If importing a new character and its clips together, let the import plan
   create the source skeleton asset. If importing clips to animate an already
   imported character, set **Target Skeleton Asset** to that character's
   existing `.lskeleton` asset.
5. Review the plan and resolve any warning that an animation has no target
   skeleton before running the import.
6. Import and confirm that the resulting `.lanim` clip and target `.lskeleton`
   are in the intended project content folders.
7. Assign the clip in an Animation Blueprint and compile/preview it against
   the intended skeletal mesh.

## Skeleton selection rules

The target-skeleton setting is a virtual asset path, not a free-form skeleton
name. When it is set, the import plan uses that existing skeleton for the clip
instead of creating/choosing a new source-file skeleton for that clip. This is
important for separate clip files: otherwise the clip can end up with a
different skeleton asset identity from the already-imported character.

When no target skeleton is selected, the import plan can include skeleton
requests associated with the enabled clip nodes. The animation asset factory
then requires a resolvable skeleton file and asset ID. If the clip has no
compatible channels or the target skeleton cannot be loaded, import fails
rather than producing a usable-looking fallback clip.

## Output and naming

- Animation clips use the `.lanim` asset extension.
- Skeletons use `.lskeleton`.
- The common import settings control subfolders, naming prefixes and conflict
  policy. Animation output uses the animation folder/prefix settings when
  enabled.
- The import plan associates clips and generated skeleton requests so the
  resulting clip references the planned skeleton asset.

## Limitations

- The pipeline extracts clips through the model translator. Import behavior
  depends on the source format being readable by the configured model-import
  stack; this guide does not certify every format or every exporter.
- Selecting a target skeleton does not by itself guarantee semantic retarget
  quality. Validate pose, bone mapping, scale and root motion in the target
  character.
- Reimport conflict handling, source dependency discovery and package
  portability need project-specific verification.
- An imported clip is not an Animation Blueprint. Create or edit a LABG asset
  to sequence, blend and transition between clips.

If import fails, check the dialog's plan warnings, target skeleton virtual
path, skeleton file readability and clip compatibility. Source-level tests are
in `Tests/Asset/Import`; they do not replace a manual FBX/glTF import and
reimport walkthrough.

