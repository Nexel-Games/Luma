#pragma once

#include <string>
#include <vector>

#include "Luma/Material/GraphAssets.h"
#include "Luma/Material/Material.h"

// "Create Material from Textures": wires a texture set into a new Material by
// file-name tokens (split on '_', '-', '.', ' '; case-insensitive):
//   diff | albedo | basecolor | color -> Base Color
//   nor | normal | nrm               -> Normal ("dx" flips green, "gl" doesn't)
//   rough | roughness                -> Roughness (R)
//   metal | metallic | metalness     -> Metallic (R)
//   ao | occlusion                   -> Ambient Occlusion (R)
//   arm | orm                        -> AO = R, Roughness = G, Metallic = B
//   emiss | emissive                 -> Emissive Color
//   opacity | mask | alpha           -> Opacity Mask (R), blend mode Masked
//   spec | specular                  -> Specular (R)
//   gloss | glossiness               -> Roughness (R, inverted) unless a
//                                       roughness map is present (then it is
//                                       reported in `redundant`)
//   cavity                           -> Cavity (R)
//   disp | displacement | height     -> Height (R, parallax occlusion)
//   bump                             -> Bump (R)
// Textures matching none of these are left out and reported in `ignored`.
// Color space needs no setting: the importer marks data maps linear by the
// same names (IsTextureSRGB).

namespace Luma::Material {

struct MaterialFromTexturesResult {
    Material material;
    std::vector<std::string> ignored;    // virtual paths that matched no input
    std::vector<std::string> redundant;  // recognized, but a better map won
    std::string suggestedName;         // "M_<shared prefix>"
};

MaterialFromTexturesResult BuildMaterialFromTextures(
    const std::vector<std::string>& textureVirtualPaths);

struct GraphMaterialFromTexturesResult {
    GraphMaterial material;              // a clean node graph, editor-native
    std::vector<std::string> ignored;    // virtual paths that matched no input
    std::vector<std::string> redundant;  // recognized, but a better map won
    std::string suggestedName;         // "M_<shared prefix>"
};

// Same detection as BuildMaterialFromTextures, but produces a node graph with
// exactly one Texture Sample node per detected map, wired straight to the
// matching Material Output pin — no switches, constants or UV nodes for maps
// that are not present. This is what "Create Material from Textures" saves, so
// the new material opens showing only the nodes its textures need.
GraphMaterialFromTexturesResult BuildGraphMaterialFromTextures(
    const std::vector<std::string>& textureVirtualPaths);

}  // namespace Luma::Material
