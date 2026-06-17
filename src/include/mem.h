#ifndef OSMIUM_MEM_H
#define OSMIUM_MEM_H

#include "types.h"

/*
 * The core never includes libc. These wrappers are implemented by the kernel
 * (kernel/klib.c, kernel/kheap.c) on bare metal and by a thin libc shim
 * (platform/hosted/main.c) on the hosted target.
 */
void *kmalloc(size_t size);
void  kfree(void *ptr);

void  *kmemset(void *dst, int value, size_t n);
void  *kmemcpy(void *dst, const void *src, size_t n);
size_t kstrlen(const char *s);
int    kstrcmp(const char *a, const char *b);
char  *kstrcpy(char *dst, const char *src);

/* Heap-duplicate a string (portable: built on kmalloc; works on both targets). */
static inline char *kstrdup(const char *s) {
    size_t n = kstrlen(s) + 1;
    char *d = (char *)kmalloc(n);
    if (d) kmemcpy(d, s, n);
    return d;
}

#endif /* OSMIUM_MEM_H */
