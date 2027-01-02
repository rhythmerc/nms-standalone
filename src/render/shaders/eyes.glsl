// Which of the eyes is drawn. EYES: both in one pass (multiview), each into a layer of its own; else there is one.
#ifdef EYES
#extension GL_EXT_multiview : require
#define EYE gl_ViewIndex
#else
#define EYE 0
#endif
// LEAN: numbers of half the size where they are enough: colors, directions, shares. They go up to 65504, those below 6.1e-5 are 0, and they have 11 bits. The headset's GPU
// then holds more of its work at once. Places, distances, lengths squared and what is counted per meter stay whole.
#ifdef LEAN
#define H1 mediump float
#define H2 mediump vec2
#define H3 mediump vec3
#define H4 mediump vec4
#else
#define H1 float
#define H2 vec2
#define H3 vec3
#define H4 vec4
#endif
