#ifndef OSMIUM_KEYBOARD_H
#define OSMIUM_KEYBOARD_H

#include "input.h"

void keyboard_init(void);
bool keyboard_poll(input_event_t *out);  /* true if an event was dequeued */

#endif /* OSMIUM_KEYBOARD_H */
