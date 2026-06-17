#ifndef OSMIUM_NET_H
#define OSMIUM_NET_H

#include "types.h"

/*
 * Platform networking used by the Browser.
 *   - hosted:    libcurl (real HTTP + HTTPS + redirects via the host)
 *   - baremetal: from-scratch TCP/IP for http://, and an http:// request to a
 *                host-side TLS proxy (10.0.2.2:8080) for https:// URLs, since
 *                the kernel has no TLS stack.
 */

int net_available(void);

/*
 * Fetch a URL (http:// or https://; a bare host defaults to https://). The
 * response BODY is written NUL-terminated into buf (truncated to cap-1) and its
 * length stored in *out_len. Returns the HTTP status code on success, or a
 * negative value on a transport error (message in errbuf).
 */
int net_fetch(const char *url, char *buf, int cap, int *out_len,
              char *errbuf, int errcap);

#endif /* OSMIUM_NET_H */
