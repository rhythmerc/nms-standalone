#version 450
// The sea's waves, added up into a picture that repeats: how the surface leans along its two ways, how high it is, and the lean's square, which tells in the smaller levels how rough what they no longer show is.
layout(set = 3, binding = 0) uniform Waves {
    vec4 waves[64]; // how often it comes in the picture, both ways; how steep; where in its course it is
    vec4 how;       // how many; over 2 pi: the picture's size in meters
};
layout(location = 0) in vec2 v_at;
layout(location = 0) out vec4 o_waves;
void main() {
    const vec2 at = (v_at * 0.5 + 0.5) * 6.2831853;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < int(how.x); i++) {
        const vec4 w = waves[i];
        const float a = dot(w.xy, at) + w.w;
        const float l = length(w.xy);
        sum += vec3(w.xy * (-sin(a) / l), cos(a) * how.y / l) * w.z;
    }
    o_waves = vec4(sum, dot(sum.xy, sum.xy));
}
