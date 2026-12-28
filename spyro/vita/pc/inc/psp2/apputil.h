#pragma once
typedef struct { int x; } SceAppUtilInitParam;
typedef struct { int x; } SceAppUtilBootParam;
static inline int sceAppUtilInit(SceAppUtilInitParam *i, SceAppUtilBootParam *b) { return 0; }
static inline int sceAppUtilSystemParamGetInt(int id, int *v) { *v = 5; return 0; }
