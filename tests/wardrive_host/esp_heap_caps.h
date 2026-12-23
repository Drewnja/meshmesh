#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
inline size_t fakePsram=8<<20;
inline size_t heap_caps_get_free_size(int){return fakePsram;}
inline void* heap_caps_malloc(size_t n,int){fakePsram-=n;return malloc(n);}
