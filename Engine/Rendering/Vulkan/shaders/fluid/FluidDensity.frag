#version 450

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outDensity;

void main() {
    vec2 p = vUV * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 >= 1.0) discard;
    float kernel = 1.0 - r2;
    float weight = kernel * kernel * kernel;
    // Normalized reciprocal-depth moments preserve the slope of a plane
    // in perspective even where the number of contributing particles varies.
    outDensity = vec4(weight, weight * gl_FragCoord.w, 0.0, 0.0);
}
