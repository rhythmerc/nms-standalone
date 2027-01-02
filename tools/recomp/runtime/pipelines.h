// pipelines.c's side for vulkan.c
#pragma once
Import* pipelines_import(const char* name);
void pipelines_begin(uint64_t commands); // a command buffer from its start
int pipelines_draw(uint64_t commands); // before each draw that is seen
void pipelines_said(void);
uint32_t pipelines_compute(uint32_t* size); // the shader this thread has bound for compute jobs: a number for it, and its length
