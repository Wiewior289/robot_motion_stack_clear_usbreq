#ifndef RENODE_DUAL_DIAGNOSTIC_STRING_H
#define RENODE_DUAL_DIAGNOSTIC_STRING_H
#include <stddef.h>
void *memset(void *dst, int value, size_t count);
void *memcpy(void *dst, const void *src, size_t count);
void *memmove(void *dst, const void *src, size_t count);
int memcmp(const void *left, const void *right, size_t count);
#endif
