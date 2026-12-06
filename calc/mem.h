#pragma once
#include <stddef.h>
#include <stdint.h>

// Heap memory. The app image itself must fit in 64 KB (RAM ends 64 KB after the load address),
// so large buffers and the unpacked fonts live on the OS heap.
#ifdef CPCHAT_HOST
#include <stdlib.h>
inline void *memAlloc(size_t n) { return malloc(n); }
inline void memFree(void *p) { free(p); }
#else
#include <sdk/os/mem.h>
inline bool memResolved(const void *fp) {
    uintptr_t v = (uintptr_t)fp;
    return v != 0 && (v & 0xFFFF0000u) != 0xDEAD0000u;
}
inline void *memAlloc(size_t n) {
    if (!memResolved((const void *)_FP_Mem_Malloc)) return nullptr;
    return Mem_Malloc(n);
}
inline void memFree(void *p) {
    if (p && memResolved((const void *)Mem_Free)) Mem_Free(p);
}
#endif
