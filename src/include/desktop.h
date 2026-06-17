#ifndef OSMIUM_DESKTOP_H
#define OSMIUM_DESKTOP_H

#include "surface.h"
#include "input.h"

/* The entire platform-facing API. A platform sets up a framebuffer + event
 * source, then drives these four calls in a loop. */
void desktop_init(int screen_w, int screen_h);
void desktop_handle_event(const input_event_t *ev);
void desktop_update(double dt);
void desktop_render(surface_t *fb);

#endif /* OSMIUM_DESKTOP_H */
