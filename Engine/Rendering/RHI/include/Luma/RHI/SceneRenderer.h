#pragma once

#include "Luma/RHI/MaterialGpuDesc.h"
#include "Luma/RHI/MeshData.h"
#include "Luma/RHI/Renderer.h"

namespace Luma {

// GPU residency for scene content: meshes, textures and materials. A backend
// implements this next to its scene pass; the editor uploads assets through
// it and references the returned handles from SceneInstance.
//
// `key` identifies the source asset (e.g. a hash of its virtual path):
// uploading the same key again returns the existing handle (meshes and
// textures) or rewrites the entry in place (materials). Released resources are
// destroyed once the GPU no longer uses them.
class SceneRenderer {
public:
    virtual ~SceneRenderer() = default;

    virtual MeshHandle UploadMesh(u64 key, const MeshData& mesh) = 0;
    virtual void ReleaseMesh(MeshHandle mesh) = 0;

    // Rewrites an uploaded mesh's geometry in place, for CPU-simulated dynamic
    // meshes (cloth, soft bodies, fluid surfaces) that change every frame. The
    // handle stays valid; vertex/index counts may change. Old GPU buffers are
    // retired safely once no in-flight frame can still draw them. Returns false
    // if the backend has no dynamic-mesh support (the default) or the handle is
    // invalid — callers that need deformables check the result. Create the mesh
    // first with UploadMesh, then update it each frame with this.
    virtual bool UpdateDynamicMesh(MeshHandle mesh, const MeshData& data) {
        (void)mesh;
        (void)data;
        return false;
    }
    // Gives an uploaded mesh its LOD chain (LOD1..; empty = LOD0 only), e.g.
    // once a background job built it. False when the LODs don't fit the mesh.
    virtual bool SetMeshLods(MeshHandle mesh, const std::vector<MeshLodData>& lods) {
        (void)mesh;
        (void)lods;
        return false;
    }

    virtual GpuTextureHandle UploadTexture(u64 key, const TextureUploadDesc& texture) = 0;
    virtual void ReleaseTexture(GpuTextureHandle texture) = 0;

    // Creates or replaces the material for `key` (kDefaultMaterialKey always
    // maps to kDefaultMaterialHandle). Its pipelines are built for every pass
    // in `material`; until all exist, the handle keeps drawing with the
    // previous shader set (or not at all, for a new material).
    virtual MaterialHandle UpdateMaterial(u64 key, const CompiledMaterialGpu& material,
                                          const MaterialParameterBlock& parameters) = 0;
    // New parameter values for an existing material (instance edits,
    // collection changes): no shader or pipeline work.
    virtual void UpdateMaterialParameters(MaterialHandle material, const MaterialParameterBlock& parameters) = 0;
    virtual void ReleaseMaterial(MaterialHandle material) = 0;

    // Built-in shapes, uploaded when the backend starts.
    virtual MeshHandle PrimitiveMesh(MeshPrimitive primitive) const = 0;

    // Latest GPU state of a shallow-water region (ShallowWaterView): nx*nz
    // (h, hu, hv, foam), a few frames old. False when none is available yet.
    virtual bool ReadShallowWater(u64 identity, std::vector<Math::Vec4>& state, u64& resetKey) {
        (void)identity;
        (void)state;
        (void)resetKey;
        return false;
    }
};

}  // namespace Luma
