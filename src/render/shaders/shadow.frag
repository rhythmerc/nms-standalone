#version 450
// What casts a shadow: only its depth counts, and the holes in it.
layout(location = 2) in vec4 v_uv;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
#ifdef COVER // (the scene's own depth, drawn first)
#extension GL_GOOGLE_include_directive : require
#include "cover.glsl"
void main() {
    const int in_ = covered(texture(color_map, vec3(v_uv.xy, 0.0)).a);
    if (in_ == 0) discard;
    gl_SampleMask[0] = in_;
}
#else
void main() { if (texture(color_map, vec3(v_uv.xy, 0.0)).a < 0.35) discard; }
#endif
