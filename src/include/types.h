#ifndef OSMIUM_TYPES_H
#define OSMIUM_TYPES_H

/* Freestanding headers are provided by the compiler on both targets. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define OS_NAME    "Osmium"
#define OS_VERSION "0.1"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(v, lo, hi) MAX(lo, MIN(v, hi))
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#endif /* OSMIUM_TYPES_H */
