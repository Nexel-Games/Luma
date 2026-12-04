#version 450
layout(push_constant) uniform Params { mat4 viewProjection; } p;
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inColor;
layout(location = 0) out vec4 vColor;
void main() { gl_Position = p.viewProjection * vec4(inPosition, 1.0); vColor = inColor; }
