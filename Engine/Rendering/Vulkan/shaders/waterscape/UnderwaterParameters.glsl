// UnderwaterParameters.glsl - Parameter block layout MP(0)..MP(8) for the
// native Waterscape Underwater post-process pass.

#ifndef LUMA_WATERSCAPE_UNDERWATER_PARAMETERS_GLSL
#define LUMA_WATERSCAPE_UNDERWATER_PARAMETERS_GLSL

#include "../material_params.glsl"

// MP(0): rgb = fogColor,               a = fogStartDistance
// MP(1): x = fogEndDistance,           y = fogFalloff,         z = opticalDensity,        w = scatteringIntensity
// MP(2): rgb = absorption,             a = submersionWeight (0..1)
// MP(3): rgb = scattering,             a = waterSurfaceY (world-space waterline)
// MP(4): x = rippleStrength,           y = rippleFrequency,    z = rippleSpeed,           w = secondaryRippleStrength
// MP(5): x = secondaryRippleFrequency, y = lensScale,          z = lensStrength,          w = edgeFalloff
// MP(6): x = blurStrength,             y = blurRadius,         z = blurQuality (0..3),    w = blurDepthThreshold
// MP(7): x = causticsIntensity,        y = causticsScale,      z = causticsSpeed,         w = waterlineThickness
// MP(8): x = flags bitmask (1=depthFog, 2=ripple, 4=lens, 8=blur, 16=caustics, 32=waterline)
//        y = waveAmplitude,            z = waveFrequency,      w = waveSpeed

vec3  UwFogColor()             { return MP(0).rgb; }
float UwFogStart()             { return max(MP(0).a, 0.0); }
float UwFogEnd()               { return max(MP(1).x, UwFogStart() + 0.001); }
float UwFogFalloff()           { return max(MP(1).y, 0.001); }
float UwOpticalDensity()       { return max(MP(1).z, 0.0); }
float UwScatteringIntensity()  { return max(MP(1).w, 0.0); }
vec3  UwAbsorption()           { return max(MP(2).rgb, vec3(0.0)); }
float UwSubmersionWeight()     { return clamp(MP(2).a, 0.0, 1.0); }
vec3  UwScattering()           { return max(MP(3).rgb, vec3(0.0)); }
float UwWaterSurfaceY()        { return MP(3).a; }
float UwRippleStrength()       { return max(MP(4).x, 0.0); }
float UwRippleFreq()           { return max(MP(4).y, 0.1); }
float UwRippleSpeed()          { return MP(4).z; }
float UwRippleStrength2()      { return max(MP(4).w, 0.0); }
float UwRippleFreq2()          { return max(MP(5).x, 0.1); }
float UwLensScale()            { return clamp(MP(5).y, 0.1, 2.0); }
float UwLensStrength()         { return clamp(MP(5).z, 0.0, 1.0); }
float UwEdgeFalloff()          { return max(MP(5).w, 0.1); }
float UwBlurStrength()         { return clamp(MP(6).x, 0.0, 1.0); }
float UwBlurRadius()           { return max(MP(6).y, 0.0); }
int   UwBlurQuality()          { return int(MP(6).z + 0.5); }
float UwBlurDepthThreshold()   { return max(MP(6).w, 0.05); }
float UwCausticsIntensity()    { return max(MP(7).x, 0.0); }
float UwCausticsScale()        { return max(MP(7).y, 0.01); }
float UwCausticsSpeed()        { return MP(7).z; }
float UwWaterlineThickness()   { return max(MP(7).w, 0.005); }
uint  UwFlags()                { return floatBitsToUint(MP(8).x); }
bool  UwHasFlag(uint bit)      { return (UwFlags() & bit) != 0u; }

const uint kUwFlagDepthFog   = 1u;
const uint kUwFlagRipple     = 2u;
const uint kUwFlagLens       = 4u;
const uint kUwFlagBlur       = 8u;
const uint kUwFlagCaustics   = 16u;
const uint kUwFlagWaterline  = 32u;

#endif  // LUMA_WATERSCAPE_UNDERWATER_PARAMETERS_GLSL
