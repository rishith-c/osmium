#ifndef OSMIUM_COMPOSITOR_H
#define OSMIUM_COMPOSITOR_H

#include "window.h"

#define MAX_WINDOWS 16
#define WORKSPACES  3        /* virtual desktops */

void      comp_init(void);
void      comp_set_workarea(int w, int h);   /* screen minus taskbar (for maximize) */
bool      comp_add(window_t *w);      /* false if full */
void      comp_remove(window_t *w);   /* removes; does not destroy */
void      comp_raise(window_t *w);    /* bring to top + focus */
void      comp_cycle_focus(void);     /* Alt+Tab: round-robin window focus */
void      comp_set_workspace(int n);  /* switch the visible virtual desktop */
void      comp_send_to_workspace(window_t *w, int n);  /* move a window to desktop n */
void      comp_toggle_show_desktop(void);  /* minimize all / restore */
bool      comp_show_desktop_active(void);
int       comp_workspace(void);
window_t *comp_focused(void);
int       comp_count(void);
window_t *comp_at(int index);         /* bottom (0) .. top */

/* Returns true if the event was consumed by window chrome (titlebar/drag/
 * close) or dispatched into a window; false if it fell through to the desktop
 * (e.g. a click on empty background). */
bool comp_handle_event(const input_event_t *ev);
void comp_update(double dt);
void comp_render(surface_t *screen);

#endif /* OSMIUM_COMPOSITOR_H */
