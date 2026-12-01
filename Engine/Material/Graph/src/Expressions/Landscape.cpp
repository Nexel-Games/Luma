// Landscape expressions: world-aligned layer coordinates, automatic (height /
// slope) layer weights and the weighted layer blend. Modelled on Unreal's
// Landscape Layer Coords / Landscape Layer Blend: one weights node drives any
// number of blend nodes (one per material attribute), so Base Color, Normal
// and Roughness all follow the same layer coverage.

#include "../ExpressionBuilder.h"

namespace Luma::MaterialGraph::Detail {

namespace {

void LayerRules(Expr& e, i64 layer, bool heightOn, f64 hMin, f64 hMax, bool slopeOn, f64 sMin,
                f64 sMax) {
    // PropertyDesc copies key/label into std::string, so temporaries are fine.
    const std::string p = "l" + std::to_string(layer);
    const std::string L = "Layer " + std::to_string(layer) + " ";
    auto keep = [](const std::string& s) { return s.c_str(); };
    e.Prop(keep(p + "HeightEnabled"), keep(L + "Height Rule"), PK::Bool, B(heightOn),
           "Cover this layer by world height (metres).");
    e.Prop(keep(p + "HeightMin"), keep(L + "Height Min"), PK::Float, F(hMin));
    e.Prop(keep(p + "HeightMax"), keep(L + "Height Max"), PK::Float, F(hMax));
    e.Prop(keep(p + "HeightBlend"), keep(L + "Height Blend"), PK::Float, F(8.0),
           "Width of the fade at each height edge (metres).");
    e.Prop(keep(p + "SlopeEnabled"), keep(L + "Slope Rule"), PK::Bool, B(slopeOn),
           "Cover this layer by surface steepness (degrees from flat).");
    e.Prop(keep(p + "SlopeMin"), keep(L + "Slope Min"), PK::Float, F(sMin));
    e.Prop(keep(p + "SlopeMax"), keep(L + "Slope Max"), PK::Float, F(sMax));
    e.Prop(keep(p + "SlopeBlend"), keep(L + "Slope Blend"), PK::Float, F(6.0),
           "Width of the fade at each slope edge (degrees).");
    e.Prop(keep(p + "CurvEnabled"), keep(L + "Curvature Rule"), PK::Bool, B(false),
           "Cover this layer by surface curvature (-1 concave valleys .. +1 convex ridges).");
    e.Prop(keep(p + "CurvMin"), keep(L + "Curvature Min"), PK::Float, F(-1.0));
    e.Prop(keep(p + "CurvMax"), keep(L + "Curvature Max"), PK::Float, F(0.0));
    e.Prop(keep(p + "CurvBlend"), keep(L + "Curvature Blend"), PK::Float, F(0.3),
           "Width of the fade at each curvature edge.");
}

}  // namespace

void RegisterLandscape(ExpressionRegistry& r) {
    r.Add(Expr("LandscapeLayerCoords", "Landscape Layer Coords", "Landscape",
               "World-aligned UVs across the whole landscape (X/Z plane), so layer textures tile "
               "seamlessly over every component.")
              .Out("", VT::Float2)
              .Prop("mappingScale", "Mapping Scale", PK::Float, F(4.0),
                    "World metres covered by one texture tile.", 0.0001, 0.0)
              .Prop("mappingRotation", "Mapping Rotation", PK::Float, F(0.0), "Degrees.")
              .Prop("mappingPanU", "Mapping Pan U", PK::Float, F(0.0))
              .Prop("mappingPanV", "Mapping Pan V", PK::Float, F(0.0))
              .Keywords({"landscape", "terrain", "uv", "coords", "world"})
              .Build());

    {
        Expr e("LandscapeAutoLayerWeights", "Landscape Auto Layer Weights", "Landscape",
               "Per-pixel coverage of four landscape layers from height and slope rules. Layer 0 "
               "is the base; layers 1-3 cover it in order where their rules pass (e.g. Rock on "
               "steep slopes, Snow above a height). Feed the Weights into Landscape Layer Blend "
               "nodes.");
        e.In("Height", VT::Float1, F(0.0), "World height (defaults to Absolute World Position Y).")
            .In("Normal", VT::Float3, F(0.0), "World normal used for slope (defaults to the vertex normal).")
            .In("HeightOffset", VT::Float1, F(0.0),
                "Added to the height before the rules: feed noise here to break up the transition lines.")
            .Out("Weights", VT::Float4, "Coverage of layers 0..3 in x..w (sums to 1).");
        // Defaults: 1 = Rock on slopes, 2 = Snow on peaks, 3 unused.
        LayerRules(e, 1, false, 0.0, 0.0, true, 30.0, 90.0);
        LayerRules(e, 2, true, 60.0, 100000.0, false, 0.0, 90.0);
        LayerRules(e, 3, false, 0.0, 0.0, false, 0.0, 90.0);
        e.Keywords({"landscape", "terrain", "auto", "height", "slope", "snow", "rock", "weight"});
        r.Add(e.Build());
    }

    r.Add(Expr("LandscapeLayerBlend", "Landscape Layer Blend", "Landscape",
               "Blends up to four layer values by the Weights from Landscape Auto Layer Weights. "
               "Unconnected layers are skipped and the rest renormalised.")
              .In("Layer0", VT::Any, F(0.0), "Base layer.")
              .In("Layer1", VT::Any, F(0.0))
              .In("Layer2", VT::Any, F(0.0))
              .In("Layer3", VT::Any, F(0.0))
              .In("Weights", VT::Float4, F(0.0), "Layer coverage (Landscape Auto Layer Weights).", false)
              .Out("", VT::Any)
              .Keywords({"landscape", "terrain", "layer", "blend", "splat"})
              .Build());

    r.Add(Expr("LandscapeBiomeMask", "Landscape Biome Mask", "Landscape",
               "A large-scale world-space value-noise mask in [0,1] for biome masking: 0 in biome A "
               "regions, 1 in biome B regions, with soft borders. Drive a Lerp between two layer "
               "looks (tints / textures) with it.")
              .Out("", VT::Float1)
              .Prop("scale", "Region Size", PK::Float, F(200.0),
                    "World metres across one biome region.", 0.001, 0.0)
              .Prop("contrast", "Border Sharpness", PK::Float, F(1.0),
                    "Higher sharpens the border between biomes (1 = soft gradient).", 0.001, 0.0)
              .Keywords({"landscape", "terrain", "biome", "mask", "region", "noise"})
              .Build());

    r.Add(Expr("LandscapeHeightBlend", "Landscape Height Blend", "Landscape",
               "Sharpens the auto layer weights by each layer's own height (its height map, or base "
               "colour luminance), so boundaries interlock — the taller texture shows through in the "
               "transition — instead of a linear fade. Feed Weights from Landscape Auto Layer "
               "Weights and each layer's height source; wire the result into Landscape Layer Blend.")
              .In("Weights", VT::Float4, F(0.0), "Coverage from Landscape Auto Layer Weights.", false)
              .In("Height0", VT::Float3, F(0.0), "Base layer height source (rgb; luminance taken).")
              .In("Height1", VT::Float3, F(0.0))
              .In("Height2", VT::Float3, F(0.0))
              .In("Height3", VT::Float3, F(0.0))
              .Out("", VT::Float4)
              .Prop("width", "Transition Width", PK::Float, F(0.2),
                    "Width of the height transition band (smaller = sharper interlock).", 0.001, 0.0)
              .Keywords({"landscape", "terrain", "height", "blend", "heightlerp", "interlock"})
              .Build());

    // --- Asset blending (environmental assets inheriting the landscape) ---------
    r.Add(Expr("LandscapeContactMask", "Landscape Contact Mask", "Landscape",
               "Blend mask for an asset meeting the ground: 1 at the terrain surface, fading to 0 "
               "over Distance metres of vertical gap. Feed Terrain Height (and Validity) from the "
               "landscape surface cache; drive Landscape Asset Blend with the result.")
              .In("TerrainHeight", VT::Float1, F(0.0), "World Y of the terrain surface below this point.")
              .In("Validity", VT::Float1, F(1.0), "1 where terrain data exists, 0 off the landscape.")
              .Out("", VT::Float1)
              .Prop("distance", "Distance", PK::Float, F(0.5),
                    "Vertical gap (metres) over which the blend fades out.", 0.0001, 0.0)
              .Prop("falloff", "Falloff", PK::Float, F(2.0),
                    "Shapes the fade; higher hugs the ground more tightly.", 0.001, 0.0)
              .Prop("strength", "Strength", PK::Float, F(0.76),
                    "Maximum blend toward the landscape (0..1).", 0.0, 1.0)
              .Keywords({"landscape", "asset", "blend", "contact", "terrain", "mask"})
              .Build());

    r.Add(Expr("LandscapeAssetBlend", "Landscape Asset Blend", "Landscape",
               "Blends an asset attribute (Base Color, Roughness, …) toward the landscape's by the "
               "contact mask, so the asset inherits the surface it sits on.")
              .In("Asset", VT::Float3, F(0.0), "The asset's own attribute.")
              .In("Terrain", VT::Float3, F(0.0), "The landscape's attribute (surface cache).")
              .In("Mask", VT::Float1, F(0.0), "Contact mask (Landscape Contact Mask).")
              .Out("", VT::Float3)
              .Keywords({"landscape", "asset", "blend", "lerp", "terrain", "inherit"})
              .Build());

    r.Add(Expr("LandscapeNormalBlend", "Landscape Normal Blend", "Landscape",
               "Blends an asset's normal toward the landscape surface normal within the contact band "
               "(both in the same space). Use for the Normal output of a blended asset.")
              .In("AssetNormal", VT::Float3, F(0.0))
              .In("TerrainNormal", VT::Float3, F(0.0))
              .In("Mask", VT::Float1, F(0.0), "Contact mask (Landscape Contact Mask).")
              .Out("", VT::Float3)
              .Prop("strength", "Normal Strength", PK::Float, F(1.0),
                    "How much the terrain normal takes over within the band (0..1).", 0.0, 1.0)
              .Keywords({"landscape", "asset", "blend", "normal", "terrain"})
              .Build());

    {
        Expr e("LandscapeHeightSample", "Landscape Height Sample", "Landscape",
               "Samples the landscape height cache at this point's world XZ: Height is the terrain "
               "surface world Y, Validity is 1 over the landscape and 0 off it. Feed into Landscape "
               "Contact Mask. The engine sets the texture and the world mapping when asset blending "
               "is enabled; the mapping can also be driven manually for custom setups.");
        e.Out("Height", VT::Float1)
            .Out("Validity", VT::Float1)
            .Prop("originX", "Origin X", PK::Float, F(0.0), "World X of the cache's min corner.")
            .Prop("originZ", "Origin Z", PK::Float, F(0.0), "World Z of the cache's min corner.")
            .Prop("sizeX", "Size X", PK::Float, F(100.0), "World extent the cache covers in X.", 0.0001, 0.0)
            .Prop("sizeZ", "Size Z", PK::Float, F(100.0), "World extent the cache covers in Z.", 0.0001, 0.0)
            .Prop("heightBase", "Height Base", PK::Float, F(0.0), "World Y of stored value 0.")
            .Prop("heightRange", "Height Range", PK::Float, F(256.0), "World Y span of the stored [0,1].")
            .ParamMeta("Texture")
            .Asset("texture", "Height Cache", "Texture");
        SamplerProps(e);
        e.Keywords({"landscape", "asset", "height", "cache", "sample", "terrain"});
        r.Add(e.Build());
    }

    {
        Expr e("LandscapeTerrainNormal", "Landscape Terrain Normal", "Landscape",
               "World-space terrain surface normal at this point's world XZ, from the landscape "
               "height cache. Feed the Normal input of Landscape Auto Layer Weights so an asset "
               "evaluates the terrain's own slope (dirt on flats, rock on cliffs).");
        e.Out("", VT::Float3)
            .Prop("originX", "Origin X", PK::Float, F(0.0))
            .Prop("originZ", "Origin Z", PK::Float, F(0.0))
            .Prop("sizeX", "Size X", PK::Float, F(100.0), "", 0.0001, 0.0)
            .Prop("sizeZ", "Size Z", PK::Float, F(100.0), "", 0.0001, 0.0)
            .Prop("heightRange", "Height Range", PK::Float, F(256.0))
            .Prop("cell", "Sample Spacing", PK::Float, F(1.0), "World distance between samples.", 0.001, 0.0)
            .ParamMeta("Texture")
            .Asset("texture", "Height Cache", "Texture");
        SamplerProps(e);
        e.Keywords({"landscape", "asset", "terrain", "normal", "slope", "cache"});
        r.Add(e.Build());
    }

    {
        Expr e("LandscapeTriplanarSample", "Landscape Triplanar Sample", "Landscape",
               "Samples a texture for a landscape layer with optional world-space triplanar "
               "projection and optional distance macro tiling (the two are independent). Triplanar "
               "samples on the three axis planes and blends by the surface normal so textures do "
               "not stretch on cliffs; Planar keeps the flat world X/Z projection. Sampler Type = "
               "Normal unpacks and reorients a normal map. Use for a layer's Base Color or Normal.");
        e.Out("", VT::Float3)
            .Enum("projection", "Projection", {"Triplanar", "Planar"}, 0,
                  "Triplanar removes stretching on slopes; Planar is the flat world X/Z projection "
                  "(use with distance tiling alone).")
            .Prop("mappingScale", "Texture Tiling", PK::Float, F(4.0),
                  "World metres covered by one texture tile.", 0.0001, 0.0)
            .Prop("sharpness", "Blend Sharpness", PK::Float, F(4.0),
                  "Higher narrows the blend toward the dominant axis (less overlap). Triplanar only.",
                  1.0, 0.0)
            .Prop("macroScale", "Distance Macro Scale", PK::Float, F(1.0),
                  "At distance, cross-fade to a tiling this many times larger to hide the texture "
                  "repeat (1 = off).", 1.0, 0.0)
            .Prop("fadeDistance", "Distance Fade (m)", PK::Float, F(1500.0),
                  "Camera distance at which the macro tiling fully takes over.", 1.0, 0.0)
            .ParamMeta("Texture")
            .Asset("texture", "Texture", "Texture");
        SamplerProps(e);
        e.Keywords({"landscape", "terrain", "triplanar", "world", "cliff", "stretch", "slope"});
        r.Add(e.Build());
    }
}

}  // namespace Luma::MaterialGraph::Detail
