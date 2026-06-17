#ifndef OSMIUM_PYLITE_H
#define OSMIUM_PYLITE_H

#include "types.h"

/*
 * pylite - a small from-scratch Python-subset interpreter.
 *
 * Supports: int/float/str/bool/None, lists and list comprehensions, variables,
 * arithmetic/comparison/boolean operators, indexing, if/elif/else, while, for-in,
 * break/continue, def/return (recursion), and the builtins
 * print/len/range/str/int/float/abs/sum/bool/min/max.
 *
 * It is NOT CPython: no modules, classes, exceptions, closures, kwargs, slices,
 * dicts, or a standard library. It runs freestanding (kernel or hosted) using
 * only the mem.h allocator, via a per-run bump arena freed on pylite_free.
 */

typedef void (*pylite_out_fn)(void *ctx, const char *text);

typedef struct pylite pylite;

pylite *pylite_new(pylite_out_fn out, void *ctx);
void    pylite_free(pylite *p);

/* Execute a complete program. Output (print, errors) is delivered via `out`. */
void    pylite_exec(pylite *p, const char *source);

#endif /* OSMIUM_PYLITE_H */
