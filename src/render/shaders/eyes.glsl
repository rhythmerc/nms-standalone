// Which of the eyes is drawn. EYES: both in one pass (multiview), each into a layer of its own; else there is one.
#ifdef EYES
#extension GL_EXT_multiview : require
#define EYE gl_ViewIndex
#else
#define EYE 0
#endif
