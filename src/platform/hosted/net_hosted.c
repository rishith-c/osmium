/* Hosted networking backend: real HTTP + HTTPS via libcurl (the host's TLS). */
#include "net.h"

#include <string.h>
#include <curl/curl.h>

int net_available(void) { return 1; }

struct buf { char *p; int cap, len; };

static size_t on_data(void *ptr, size_t sz, size_t nm, void *ud) {
    struct buf *b = (struct buf *)ud;
    int n = (int)(sz * nm);
    int copy = n;
    if (b->len + copy > b->cap - 1) copy = b->cap - 1 - b->len;
    if (copy > 0) { memcpy(b->p + b->len, ptr, copy); b->len += copy; }
    return sz * nm; /* consume all so curl keeps going */
}

int net_fetch(const char *url, char *buf, int cap, int *out_len,
              char *errbuf, int errcap) {
    if (out_len) *out_len = 0;
    buf[0] = 0;

    char full[1024];
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0)
        snprintf(full, sizeof(full), "https://%s", url);
    else
        snprintf(full, sizeof(full), "%s", url);
    /* the guest reaches the host proxy at 10.0.2.2; on the host it's localhost */
    char *gw = strstr(full, "10.0.2.2");
    if (gw) {
        char tmp[1024];
        *gw = 0;
        snprintf(tmp, sizeof(tmp), "%s127.0.0.1%s", full, gw + 8);
        snprintf(full, sizeof(full), "%s", tmp);
    }

    CURL *c = curl_easy_init();
    if (!c) { if (errbuf) snprintf(errbuf, errcap, "curl init failed"); return -1; }

    struct buf b = { buf, cap, 0 };
    curl_easy_setopt(c, CURLOPT_URL, full);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Mozilla/5.0 (Osmium)");
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "identity");

    CURLcode rc = curl_easy_perform(c);
    if (rc != CURLE_OK) {
        if (errbuf) snprintf(errbuf, errcap, "%s", curl_easy_strerror(rc));
        curl_easy_cleanup(c);
        return -2;
    }
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);

    buf[b.len] = 0;
    if (out_len) *out_len = b.len;
    return (int)code;
}
