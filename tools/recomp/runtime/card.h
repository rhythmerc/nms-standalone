// card.c's side for vulkan.c
#pragma once
int card_like(void); // the game is told of another card than the PC's
int card_has(const char* extension);
void card_asked(const VkDeviceCreateInfo* i);
Import* card_import(const char* name);
void* vulkan_host(const char* name); // vulkan.c: the system's own
