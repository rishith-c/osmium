#ifndef OSMIUM_SETTINGS_H
#define OSMIUM_SETTINGS_H

#include "surface.h"
#include "window.h"

/* Global, user-tunable state shared across the desktop and apps. */
typedef struct {
    int    bg_index;     /* index into settings_bg_palette */
    double donut_speed;  /* angular-velocity multiplier */
    bool   show_clock;
} osmium_settings_t;

extern osmium_settings_t g_settings;

#define SETTINGS_BG_COUNT 5
extern const uint32_t settings_bg_palette[SETTINGS_BG_COUNT];

static inline uint32_t settings_bg_color(void) {
    return settings_bg_palette[g_settings.bg_index];
}

window_t *settings_window_create(int x, int y);

/* load persisted settings (theme/bg/speed/clock) from the VFS into globals */
void settings_load_conf(void);

#endif /* OSMIUM_SETTINGS_H */
