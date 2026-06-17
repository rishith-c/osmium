#include "kheap.h"
#include "mem.h"

/*
 * First-fit heap with address-ordered blocks and coalescing on free. Simple and
 * adequate for a prototype: window buffers and app state are allocated here.
 */
typedef struct hblock {
    size_t          size;   /* payload bytes */
    struct hblock  *next;   /* next block in address order */
    int             used;
} hblock_t;

static hblock_t *g_head;
static size_t    g_used;

#define ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((size_t)(a) - 1))

void kheap_init(void *base, size_t size) {
    g_head = (hblock_t *)base;
    g_head->size = size - sizeof(hblock_t);
    g_head->next = NULL;
    g_head->used = 0;
    g_used = 0;
}

size_t kheap_used(void) { return g_used; }

void *kmalloc(size_t want) {
    if (want == 0) return NULL;
    want = ALIGN_UP(want, 16);
    for (hblock_t *b = g_head; b; b = b->next) {
        if (b->used || b->size < want) continue;
        /* split if there's room for another header + a little payload */
        if (b->size >= want + sizeof(hblock_t) + 16) {
            hblock_t *n = (hblock_t *)((uint8_t *)(b + 1) + want);
            n->size = b->size - want - sizeof(hblock_t);
            n->next = b->next;
            n->used = 0;
            b->next = n;
            b->size = want;
        }
        b->used = 1;
        g_used += b->size;
        return (void *)(b + 1);
    }
    return NULL; /* out of memory */
}

void kfree(void *ptr) {
    if (!ptr) return;
    hblock_t *b = (hblock_t *)ptr - 1;
    b->used = 0;
    g_used -= b->size;
    /* coalesce forward */
    for (hblock_t *c = g_head; c; c = c->next) {
        while (c->next && !c->used && !c->next->used &&
               (uint8_t *)(c + 1) + c->size == (uint8_t *)c->next) {
            c->size += sizeof(hblock_t) + c->next->size;
            c->next = c->next->next;
        }
    }
}
