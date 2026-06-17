/* Hosted networking backend: real HTTP via the host's BSD sockets. */
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>

int net_available(void) { return 1; }

static void seterr(char *e, int cap, const char *m) {
    if (e && cap > 0) { int i = 0; for (; m[i] && i < cap - 1; i++) e[i] = m[i]; e[i] = 0; }
}

int net_http_get(const char *host, int port, const char *path,
                 char *buf, int cap, int *out_len, char *errbuf, int errcap) {
    if (out_len) *out_len = 0;
    char portstr[8];
    snprintf(portstr, sizeof(portstr), "%d", port ? port : 80);

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, portstr, &hints, &res) != 0 || !res) {
        seterr(errbuf, errcap, "DNS lookup failed");
        return -1;
    }

    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) { freeaddrinfo(res); seterr(errbuf, errcap, "socket() failed"); return -2; }
    if (connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
        close(fd); freeaddrinfo(res); seterr(errbuf, errcap, "connect failed"); return -3;
    }
    freeaddrinfo(res);

    char req[1024];
    int rn = snprintf(req, sizeof(req),
        "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Osmium/0.1\r\n"
        "Accept: text/html,text/plain\r\nConnection: close\r\n\r\n",
        path && path[0] ? path : "/", host);
    if (write(fd, req, rn) != rn) { close(fd); seterr(errbuf, errcap, "write failed"); return -4; }

    /* read entire response */
    static char raw[1 << 20];
    int total = 0, n;
    while ((n = (int)read(fd, raw + total, (int)sizeof(raw) - 1 - total)) > 0) {
        total += n;
        if (total >= (int)sizeof(raw) - 1) break;
    }
    close(fd);
    raw[total] = 0;
    if (total == 0) { seterr(errbuf, errcap, "empty response"); return -5; }

    /* parse status code */
    int status = 0;
    if (total > 12 && strncmp(raw, "HTTP/", 5) == 0) {
        const char *sp = strchr(raw, ' ');
        if (sp) status = (int)strtol(sp + 1, NULL, 10);
    }

    /* split headers / body */
    char *body = strstr(raw, "\r\n\r\n");
    body = body ? body + 4 : raw;
    int blen = total - (int)(body - raw);
    if (blen < 0) blen = 0;
    if (blen > cap - 1) blen = cap - 1;
    memcpy(buf, body, blen);
    buf[blen] = 0;
    if (out_len) *out_len = blen;
    return status ? status : 200;
}
