#ifndef OSMIUM_CLIPBOARD_H
#define OSMIUM_CLIPBOARD_H

/* A single global text clipboard shared across apps. */
void        clipboard_set(const char *text, int len);
const char *clipboard_get(void);   /* NUL-terminated; "" if empty */
int         clipboard_len(void);

#endif /* OSMIUM_CLIPBOARD_H */
