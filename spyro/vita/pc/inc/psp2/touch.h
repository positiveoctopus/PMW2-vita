#pragma once
enum { SCE_TOUCH_PORT_BACK = 1, SCE_TOUCH_SAMPLING_STATE_START = 1 };
typedef struct { int reportNum; struct { int x, y; } report[8]; } SceTouchData;
static inline int sceTouchPeek(int p, SceTouchData *t, int n) { return 0; }
static inline int sceTouchSetSamplingState(int p, int s) { return 0; }
