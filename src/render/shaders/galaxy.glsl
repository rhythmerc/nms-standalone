// What the galaxy's shaders share (render/galaxy.h). Its points are 48 bytes each: how large, how strong, which of a picture's channels, how far a star
// is born; where, how bright; a color, and a number of its own (or of a dark cloud: which way it lies, and where in its picture it begins).
#include "eyes.glsl"
#ifdef VERTEX
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2], rights[2], tops[2], backs[2]; vec4 fade, drift; };
layout(location = 0) in vec4 a_how;
layout(location = 1) in vec4 a_at;
layout(location = 2) in vec4 a_color;
vec2 corner() { const int k = gl_VertexIndex % 6; return vec2(k == 1 || k >= 4 ? 0.5 : -0.5, k == 2 || k == 3 || k == 4 ? 0.5 : -0.5); }
float far_off(vec3 p) { return clamp((distance(p, eyes[EYE].xyz) - fade.x) * fade.y, 0.0, 1.0); }
vec3 facing(vec2 c) { return a_at.xyz + (rights[EYE].xyz * c.x + tops[EYE].xyz * c.y) * a_how.x; }
float own_number(vec2 with) { return fract(sin(dot(a_at.xz, with)) * 43758.5453); }
#endif
