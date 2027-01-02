// A headset and its controllers, as the runtime (vr.c) needs them; from our renderer (NMS_VR=xr: OpenXR) or made up (NMS_VR=sim).
// Matrices are 3 rows of 4, meters, y up, -z ahead, from the floor.
#pragma once
#include <stdint.h>
enum { NMS_LOWER = 1, NMS_UPPER = 2, NMS_STICK = 4, NMS_SYSTEM = 8 }; // A or X, B or Y, the stick pressed, the menu's
typedef struct NmsHand {
    float hold[12], aim[12];
    float trigger, grip, stick[2];
    uint32_t pressed;
    int32_t here;
} NmsHand;
typedef struct NmsHeadset {
    uint32_t width, height;   // of an eye
    float hz;
    float tangents[2][4];     // left, right, up, down of each eye, up positive
    float eye[2][12];         // each eye from the head
    float head[12];
    NmsHand hand[2];
    int64_t shown_at;         // when this frame is seen, ns; 0: not known
    int32_t on;               // worn, and frames are wanted; asked with 2: the head is the wearer's although there are scripted hands
} NmsHeadset;
