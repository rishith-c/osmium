#ifndef OSMIUM_NET_H
#define OSMIUM_NET_H

#include "types.h"

/*
 * Platform networking interface used by the Browser app.
 *   - hosted:    implemented with BSD sockets (real internet via the host)
 *   - baremetal: implemented with the from-scratch e1000 + TCP/IP stack
 * HTTP only (no TLS) on both targets.
 */

int net_available(void);

/*
 * Perform an HTTP/1.0 GET of http://host:port/path. The response BODY is written
 * NUL-terminated into buf (truncated to cap-1) and its length stored in *out_len.
 * Returns the HTTP status code (e.g. 200) on success, or a negative value on a
 * transport error (with a message in errbuf).
 */
int net_http_get(const char *host, int port, const char *path,
                 char *buf, int cap, int *out_len, char *errbuf, int errcap);

#endif /* OSMIUM_NET_H */
