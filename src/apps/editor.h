#ifndef OSMIUM_EDITOR_H
#define OSMIUM_EDITOR_H

#include "surface.h"
#include "input.h"

#define ED_MAX_LINES 512

/* A reusable multi-line text editing widget (used by Notes and Python). */
typedef struct {
    char  *lines[ED_MAX_LINES];
    int    cap[ED_MAX_LINES];
    int    nlines;
    int    cx, cy;     /* cursor column, row */
    int    scroll;     /* first visible row  */
    double blink;
} editor_t;

void  editor_init(editor_t *ed);
void  editor_free(editor_t *ed);
void  editor_set_text(editor_t *ed, const char *text);
char *editor_get_text(editor_t *ed);          /* caller frees */
void  editor_key(editor_t *ed, const input_event_t *ev);
void  editor_update(editor_t *ed, double dt);
void  editor_draw(editor_t *ed, surface_t *s, int x, int y, int w, int h,
                  uint32_t bg, uint32_t fg, bool focused);

#endif /* OSMIUM_EDITOR_H */
