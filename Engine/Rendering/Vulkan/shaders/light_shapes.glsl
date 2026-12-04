#ifndef LUMA_LIGHT_SHAPES_GLSL
#define LUMA_LIGHT_SHAPES_GLSL

// Area-light shaping (Karis 2013, "Real Shading in Unreal Engine 4") — LUT-free.
// For a light with a source radius (sphere: point/spot), a tube length (tube) or
// rect size, pick the point on the shape most representative of the specular
// reflection and bias the lobe roughness so the highlight softens and (for tubes)
// stretches. Degenerate size (0) returns the punctual direction unchanged, so a
// zero-size light matches the old point-light result exactly.
//
// `toCenterOut` is the vector from the surface point to the representative point
// (caller normalizes for the light direction); `roughnessBiasOut` widens the
// specular lobe. Attenuation should still use the light-centre distance.

vec3 LumaAreaRepresentative(vec3 worldPos, vec3 N, vec3 V, Light light,
                            out float roughnessBiasOut) {
    roughnessBiasOut = 0.0;
    vec3 toCenter = light.posType.xyz - worldPos;
    float type = light.posType.w;
    float srcRadius = max(light.spot.w, 0.0);
    float tubeLen = max(light.area.x, 0.0);
    float rectW = max(light.area.y, 0.0);
    float rectH = max(light.area.z, 0.0);
    // Rect: approximate the specular source as a sphere spanning its extent.
    if (type > 3.5 && type < 4.5) srcRadius = max(srcRadius, 0.5 * max(rectW, rectH));

    vec3 R = reflect(-V, N);  // specular reflection direction

    // Tube (type 3): closest point on the emitter segment to the reflection ray.
    if (type > 2.5 && type < 3.5 && tubeLen > 0.0) {
        vec3 axis = normalize(light.dirRange.xyz);
        vec3 L0 = toCenter - axis * (tubeLen * 0.5);
        vec3 Ld = axis * tubeLen;
        float rdLd = dot(R, Ld);
        float denom = dot(Ld, Ld) - rdLd * rdLd;
        float t = denom > 1e-5 ? (dot(R, L0) * rdLd - dot(L0, Ld)) / denom : 0.0;
        toCenter = L0 + Ld * clamp(t, 0.0, 1.0);
    }

    // Sphere representative point: closest point on the sphere to the ray.
    if (srcRadius > 0.0) {
        vec3 centerToRay = dot(toCenter, R) * R - toCenter;
        float ctrLen = length(centerToRay);
        vec3 closest = toCenter + centerToRay * clamp(srcRadius / max(ctrLen, 1e-4), 0.0, 1.0);
        float dist = max(length(closest), 1e-4);
        roughnessBiasOut = clamp(srcRadius / (2.0 * dist), 0.0, 0.5);
        return closest;
    }
    return toCenter;
}

#endif  // LUMA_LIGHT_SHAPES_GLSL
