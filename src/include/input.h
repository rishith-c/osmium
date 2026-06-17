#ifndef OSMIUM_INPUT_H
#define OSMIUM_INPUT_H

#include "types.h"

enum {
    EV_NONE = 0,
    EV_KEY_DOWN,
    EV_KEY_UP,
    EV_MOUSE_MOVE,   /* mx,my = absolute screen coords */
    EV_MOUSE_BUTTON  /* button + pressed, at mx,my      */
};

/* Special (non-ASCII) key codes reported in `key`. Printable keys also set
 * `ch` to their ASCII value. */
enum {
    KEY_ENTER = 0x0100,
    KEY_BACKSPACE,
    KEY_TAB,
    KEY_ESC,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_UP,
    KEY_DOWN,
    KEY_SHIFT,
    KEY_CTRL,
    KEY_ALT,
    KEY_CAPS,
    KEY_DELETE,
    KEY_HOME,
    KEY_END,
    KEY_F1,
    KEY_F2,
    KEY_F3,
    KEY_F4,
    KEY_F5,
    KEY_F6,
    KEY_F7
};

enum { MOUSE_LEFT = 0, MOUSE_RIGHT = 1, MOUSE_MIDDLE = 2 };

typedef struct {
    int  type;
    int  key;     /* ASCII or KEY_* */
    char ch;      /* printable char, or 0 */
    int  mx, my;  /* absolute cursor position */
    int  button;  /* MOUSE_* */
    int  pressed; /* 1 = down, 0 = up */
} input_event_t;

#endif /* OSMIUM_INPUT_H */
