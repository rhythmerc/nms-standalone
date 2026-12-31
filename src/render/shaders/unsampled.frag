#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The depth of a frame drawn with several samples a pixel, for what reads it as a picture: out of its colors' alpha, its square root.
layout(set = 2, binding = 0) uniform highp sampler2DArray u_color;
void main() { gl_FragDepth = texelFetch(u_color, ivec3(gl_FragCoord.xy, EYE), 0).a; gl_FragDepth *= gl_FragDepth; }
