#ifndef OSMIUM_THEME_H
#define OSMIUM_THEME_H

#include "surface.h"

/* A desktop theme: colors for window chrome, the taskbar, and the menu. */
typedef struct {
    const char *name;
    uint32_t title_focus, title_blur, win_border, title_text;
    uint32_t taskbar_bg, taskbar_top, btn_bg, btn_hover, btn_text;
    uint32_t menu_bg, menu_hover;
} theme_t;

#define THEME_COUNT 4
extern const theme_t theme_table[THEME_COUNT];
extern int g_theme_index;

static inline const theme_t *theme(void) {
    int i = g_theme_index;
    if (i < 0 || i >= THEME_COUNT) i = 0;
    return &theme_table[i];
}

#endif /* OSMIUM_THEME_H */
