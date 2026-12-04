// WaterscapeLit.glsl - Default "Waterscape Lit" shader plugged into Luma's
// material_template.vert + material_forward.frag (Translucent + Refraction).
// Computes Beer-Lambert absorption, Schlick Fresnel, volume scattering,
// simulation-driven micro-ripples, and crest/shoreline foam.

#ifndef LUMA_WATERSCAPE_LIT_GLSL
#define LUMA_WATERSCAPE_LIT_GLSL

#include "WaterscapeCommon.glsl"
#include "WaterscapeOptics.glsl"
#include "WaterscapeSurface.glsl"

void LumaMaterialVertex(inout MaterialVertex V) {
    // Geometry is already displaced by WaterscapeSystem / WaterRenderBridge
    // so we do not displace twice in the vertex shader.
}

void LumaMaterialPixel(inout MaterialPixel m) {
    float timeSec = lumaFrame.time.x;
    vec2 flowDir = WsFlowDir();
    float flowSpeed = WsFlowSpeed();
    float turbulence = WsTurbulence();

    // Micro-ripples advected by Waterscape flow
    vec3 rippleN = WaterscapeMicroRippleNormal(P.worldPos.xz, flowDir, flowSpeed, turbulence, timeSec);
    m.normal = rippleN;
    LumaSetPixelNormal(rippleN);

    // Optical depth & vertical shoreline depth from scene depth buffer
    float opticalDepth = WaterscapeOpticalDepth(P.screenUV, P.worldPos);
    float verticalDepth = WaterscapeVerticalDepth(P.screenUV, P.worldPos);

    // Beer-Lambert transmission T(d) = exp(-sigma_a * d)
    vec3 sigmaA = WsAbsorption();
    vec3 transmission = WaterBeerLambertTransmission(sigmaA, opticalDepth);
    vec3 absorbedWaterColor = WsScattering() * (1.0 - transmission);

    // Schlick Fresnel + reflection roughness
    float fresnel = WaterSchlickFresnel(P.pixelNormal, P.cameraVector, WsIOR());
    float crestFoam = WaterscapeCrestFoam(P.worldNormal, P.worldPos.xz, flowDir, flowSpeed, turbulence, timeSec);
    float shoreFoam = WaterscapeShorelineFoam(verticalDepth, WsShoreFoamDist(),
                                              P.worldPos.xz, flowDir, flowSpeed, timeSec);
    float foam = clamp(max(crestFoam, shoreFoam), 0.0, 1.0);

    vec3 waterTint = mix(absorbedWaterColor, vec3(0.92, 0.96, 1.0), foam * 0.85);
    float shoreFade = smoothstep(0.0, WsShoreBlendDist(), verticalDepth);

    m.baseColor = clamp(waterTint, 0.0, 1.0);
    m.metallic = 0.0;
    m.specular = clamp(0.5 * WsReflectionInt(), 0.0, 1.0);
    m.roughness = mix(WsRoughness(), 0.75, foam);
    m.subsurfaceColor = WsScattering();
    m.refraction = mix(WsIOR(), 1.0, foam);
    // Opacity combines Fresnel reflection, Beer-Lambert attenuation, and foam,
    // fading smoothly at the shoreline.
    float waterOpacity = clamp(max(fresnel * WsReflectionInt(), 1.0 - dot(transmission, vec3(0.3333))), 0.08, 0.96);
    m.opacity = clamp(max(waterOpacity * shoreFade, foam), 0.02, 0.98);
    m.ao = 1.0;
}

#endif  // LUMA_WATERSCAPE_LIT_GLSL
