// pipelines.c's side for vulkan.c
#pragma once
Import* pipelines_import(const char* name);
void pipelines_begin(uint64_t commands); // a command buffer from its start
int pipelines_draw(uint64_t commands); // before each draw that is seen
void pipelines_said(void);
