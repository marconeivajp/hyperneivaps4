#pragma once
#define PRIO_PROCESS 0
#ifdef __cplusplus
extern "C" {
#endif
static inline int setpriority(int a, int b, int c) { (void)a; (void)b; (void)c; return 0; }
static inline int getpriority(int a, int b) { (void)a; (void)b; return 0; }
#ifdef __cplusplus
}
#endif
