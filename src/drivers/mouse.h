#ifndef OSMIUM_MOUSE_H
#define OSMIUM_MOUSE_H

#include "input.h"

void mouse_init(void);
void mouse_set_bounds(int w, int h);
bool mouse_poll(input_event_t *out);

#endif /* OSMIUM_MOUSE_H */
