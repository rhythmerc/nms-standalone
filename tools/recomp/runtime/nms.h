// What NMS's lifted code runs on: open-isolation's guest.h, and what Windows has besides.
#pragma once
#include "guest.h"
uint64_t guest_gs(const CPU* c); // the thread's own block (TEB)
// pcrecomp's own way to it is the machine's gs, which is not ours to use.
#define rd_gs64(at) rd64(guest_gs(0) + (at))
#define rd_gs32(at) rd32(guest_gs(0) + (at))
#define wr_gs64(at, v) wr64(guest_gs(0) + (at), v)
#define wr_gs32(at, v) wr32(guest_gs(0) + (at), v)
