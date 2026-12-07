#pragma once

#include "Luma/RHI/MeshData.h"
#include "Luma/ProMesh/EditableMesh.h"

// Converts editable polygon geometry into the engine's render vertex format.
// The result is derived data: triangulated faces grouped into one material
// section per slot, with per-corner vertices so UV seams and hard edges survive.

namespace Luma::ProMesh {

MeshData BuildRenderMesh(const EditableMesh& mesh);

}  // namespace Luma::ProMesh
