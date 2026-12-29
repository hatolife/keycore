#pragma once
#include <stddef.h>
// NXPはNULLコンテキスト指定で固定領域を使う。代替の動的確保を利用させない。
#define SSS_MALLOC(n) ((void)(n),(void*)0)
#define SSS_FREE(p) ((void)(p))
