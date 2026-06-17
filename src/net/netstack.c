#include "net.h"
#include "netstack.h"
#include "e1000.h"
#include "pit.h"
#include "serial.h"
#include "mem.h"

/* ===== byte helpers (all multi-byte fields are big-endian on the wire) ===== */
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t get32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

#define ETH_ARP  0x0806
#define ETH_IP   0x0800
#define IP_UDP   17
#define IP_TCP   6

static uint8_t  g_mac[6];
static uint8_t  g_bcast[6] = { 0xFF,0xFF,0xFF,0xFF,0xFF,0xFF };
static uint32_t g_ip, g_gw, g_dns, g_mask;
static int      g_ready;
static uint16_t g_ip_id = 1;

/* tiny ARP cache */
static struct { uint32_t ip; uint8_t mac[6]; int valid; } g_arp[4];

static uint8_t g_frame[1600];   /* scratch RX/TX frame */

/* ===== checksum ===== */
static uint16_t checksum(const uint8_t *d, int len, uint32_t sum) {
    int i = 0;
    for (; i + 1 < len; i += 2) sum += (uint32_t)((d[i] << 8) | d[i + 1]);
    if (i < len) sum += (uint32_t)(d[i] << 8);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum & 0xFFFF);
}

/* ===== ethernet ===== */
static int eth_send(const uint8_t dst[6], uint16_t type, const uint8_t *payload, int plen) {
    kmemcpy(g_frame, dst, 6);
    kmemcpy(g_frame + 6, g_mac, 6);
    put16(g_frame + 12, type);
    kmemcpy(g_frame + 14, payload, plen);
    int len = 14 + plen;
    if (len < 60) { kmemset(g_frame + len, 0, 60 - len); len = 60; }
    return e1000_send(g_frame, (uint16_t)len);
}

/* receive one frame (auto-answers ARP requests) until deadline; 0 = timeout */
static int rx_frame(uint8_t *buf, uint16_t *len, uint64_t deadline) {
    while (pit_ticks_ms() < deadline) {
        if (e1000_poll(buf, len)) {
            uint16_t type = get16(buf + 12);
            if (type == ETH_ARP && get16(buf + 20) == 1 /* request */) {
                uint32_t tip = get32(buf + 38);
                if (g_ip && tip == g_ip) {
                    uint8_t a[28];
                    put16(a, 1); put16(a + 2, ETH_IP); a[4] = 6; a[5] = 4;
                    put16(a + 6, 2);                       /* reply */
                    kmemcpy(a + 8, g_mac, 6); put32(a + 14, g_ip);
                    kmemcpy(a + 18, buf + 22, 6); put32(a + 24, get32(buf + 28));
                    eth_send(buf + 22, ETH_ARP, a, 28);
                }
                continue;
            }
            return 1;
        }
    }
    return 0;
}

/* ===== ARP resolve ===== */
static int arp_resolve(uint32_t ip, uint8_t mac_out[6]) {
    for (int i = 0; i < 4; i++)
        if (g_arp[i].valid && g_arp[i].ip == ip) { kmemcpy(mac_out, g_arp[i].mac, 6); return 1; }

    uint8_t a[28];
    put16(a, 1); put16(a + 2, ETH_IP); a[4] = 6; a[5] = 4; put16(a + 6, 1); /* request */
    kmemcpy(a + 8, g_mac, 6); put32(a + 14, g_ip);
    kmemset(a + 18, 0, 6); put32(a + 24, ip);

    for (int attempt = 0; attempt < 4; attempt++) {
        eth_send(g_bcast, ETH_ARP, a, 28);
        uint64_t deadline = pit_ticks_ms() + 300;
        uint16_t len;
        while (rx_frame(g_frame, &len, deadline)) {
            if (get16(g_frame + 12) == ETH_ARP && get16(g_frame + 20) == 2 &&
                get32(g_frame + 28) == ip) {
                kmemcpy(mac_out, g_frame + 22, 6);
                for (int i = 0; i < 4; i++) if (!g_arp[i].valid) {
                    g_arp[i].ip = ip; kmemcpy(g_arp[i].mac, g_frame + 22, 6); g_arp[i].valid = 1; break;
                }
                return 1;
            }
        }
    }
    return 0;
}

/* next-hop MAC for a destination IP */
static int route_mac(uint32_t dst, uint8_t mac_out[6]) {
    uint32_t nexthop = ((dst & g_mask) == (g_ip & g_mask)) ? dst : g_gw;
    return arp_resolve(nexthop, mac_out);
}

/* ===== IPv4 send ===== */
static int ip_send(uint32_t dst, uint8_t proto, const uint8_t *payload, int plen) {
    uint8_t dmac[6];
    if (dst == 0xFFFFFFFF) kmemcpy(dmac, g_bcast, 6);   /* broadcast: no ARP */
    else if (!route_mac(dst, dmac)) return 0;
    uint8_t pkt[1600];
    uint8_t *ip = pkt;
    ip[0] = 0x45; ip[1] = 0; put16(ip + 2, (uint16_t)(20 + plen));
    put16(ip + 4, g_ip_id++); put16(ip + 6, 0x4000); /* DF */
    ip[8] = 64; ip[9] = proto; put16(ip + 10, 0);
    put32(ip + 12, g_ip); put32(ip + 16, dst);
    uint16_t c = checksum(ip, 20, 0); put16(ip + 10, c);
    kmemcpy(ip + 20, payload, plen);
    return eth_send(dmac, ETH_IP, pkt, 20 + plen);
}

/* ===== UDP ===== */
static int udp_send(uint32_t dst, uint16_t sport, uint16_t dport, const uint8_t *data, int len) {
    uint8_t pl[1500];
    put16(pl, sport); put16(pl + 2, dport); put16(pl + 4, (uint16_t)(8 + len)); put16(pl + 6, 0);
    kmemcpy(pl + 8, data, len);
    return ip_send(dst, IP_UDP, pl, 8 + len);
}

/* ===== DHCP ===== */
static uint32_t g_xid = 0x4f534d01;

static int dhcp_build(uint8_t *o, int type, uint32_t req_ip, uint32_t server) {
    kmemset(o, 0, 300);
    o[0] = 1; o[1] = 1; o[2] = 6; put32(o + 4, g_xid);
    put16(o + 10, 0x8000);              /* broadcast */
    kmemcpy(o + 28, g_mac, 6);
    put32(o + 236, 0x63825363);         /* magic cookie */
    int p = 240;
    o[p++] = 53; o[p++] = 1; o[p++] = (uint8_t)type;
    if (type == 3) {                    /* REQUEST: requested IP + server id */
        o[p++] = 50; o[p++] = 4; put32(o + p, req_ip); p += 4;
        o[p++] = 54; o[p++] = 4; put32(o + p, server); p += 4;
    }
    o[p++] = 55; o[p++] = 3; o[p++] = 1; o[p++] = 3; o[p++] = 6;
    o[p++] = 255;
    return p < 300 ? 300 : p;           /* pad to a sane minimum */
}

static const uint8_t *dhcp_opt(const uint8_t *o, int len, uint8_t want, int *olen) {
    int p = 240;
    while (p < len) {
        uint8_t code = o[p++];
        if (code == 255) break;
        if (code == 0) continue;
        int l = o[p++];
        if (code == want) { *olen = l; return o + p; }
        p += l;
    }
    return NULL;
}

static int dhcp_wait(int want_type, uint32_t *yiaddr, uint32_t *server) {
    uint64_t deadline = pit_ticks_ms() + 3000;
    uint16_t len;
    while (rx_frame(g_frame, &len, deadline)) {
        if (get16(g_frame + 12) != ETH_IP || g_frame[23] != IP_UDP) continue;
        const uint8_t *udp = g_frame + 14 + 20;
        if (get16(udp + 2) != 68) continue;       /* dst port = client */
        const uint8_t *bp = udp + 8;
        if (get32(bp + 4) != g_xid) continue;
        int ol; const uint8_t *t = dhcp_opt(bp, len - (int)(bp - g_frame), 53, &ol);
        if (!t || t[0] != want_type) continue;
        *yiaddr = get32(bp + 16);
        const uint8_t *sid = dhcp_opt(bp, len - (int)(bp - g_frame), 54, &ol);
        if (sid) *server = get32(sid);
        const uint8_t *rt = dhcp_opt(bp, len - (int)(bp - g_frame), 3, &ol); if (rt) g_gw = get32(rt);
        const uint8_t *dn = dhcp_opt(bp, len - (int)(bp - g_frame), 6, &ol); if (dn) g_dns = get32(dn);
        const uint8_t *sn = dhcp_opt(bp, len - (int)(bp - g_frame), 1, &ol); if (sn) g_mask = get32(sn);
        return 1;
    }
    return 0;
}

static int dhcp_run(void) {
    uint8_t pkt[320];
    g_mask = 0xFFFFFF00;
    int n = dhcp_build(pkt, 1, 0, 0);                 /* DISCOVER */
    udp_send(0xFFFFFFFF, 68, 67, pkt, n);
    uint32_t off = 0, srv = 0;
    if (!dhcp_wait(2, &off, &srv)) return 0;          /* OFFER */
    n = dhcp_build(pkt, 3, off, srv);                 /* REQUEST */
    udp_send(0xFFFFFFFF, 68, 67, pkt, n);
    uint32_t ack = 0;
    if (!dhcp_wait(5, &ack, &srv)) return 0;          /* ACK */
    g_ip = ack;
    return 1;
}

/* ===== DNS ===== */
static int dns_resolve(const char *host, uint32_t *ip) {
    /* numeric a.b.c.d? */
    { int a, b, c, d, n = 0; const char *p = host;
      int parts[4], pi = 0, val = 0, seen = 0, ok = 1;
      for (;; p++) {
          if (*p >= '0' && *p <= '9') { val = val * 10 + (*p - '0'); seen = 1; }
          else if (*p == '.' || *p == 0) { if (!seen || pi > 3) { ok = 0; break; } parts[pi++] = val; val = 0; seen = 0; if (*p == 0) break; }
          else { ok = 0; break; }
      }
      (void)a;(void)b;(void)c;(void)d;(void)n;
      if (ok && pi == 4) { *ip = ((uint32_t)parts[0]<<24)|(parts[1]<<16)|(parts[2]<<8)|parts[3]; return 1; }
    }
    if (!g_dns) return 0;

    uint8_t q[300]; int p = 0;
    uint16_t id = 0x1234;
    put16(q, id); put16(q + 2, 0x0100); put16(q + 4, 1); put16(q + 6, 0);
    put16(q + 8, 0); put16(q + 10, 0); p = 12;
    /* qname */
    const char *h = host;
    while (*h) {
        const char *seg = h; int sl = 0;
        while (*h && *h != '.') { h++; sl++; }
        q[p++] = (uint8_t)sl;
        for (int i = 0; i < sl; i++) q[p++] = seg[i];
        if (*h == '.') h++;
    }
    q[p++] = 0;
    put16(q + p, 1); p += 2;          /* QTYPE A */
    put16(q + p, 1); p += 2;          /* QCLASS IN */

    uint16_t sport = 50000;
    for (int attempt = 0; attempt < 3; attempt++) {
        udp_send(g_dns, sport, 53, q, p);
        uint64_t deadline = pit_ticks_ms() + 1500;
        uint16_t len;
        while (rx_frame(g_frame, &len, deadline)) {
            if (get16(g_frame + 12) != ETH_IP || g_frame[23] != IP_UDP) continue;
            const uint8_t *udp = g_frame + 14 + 20;
            if (get16(udp + 2) != sport) continue;
            const uint8_t *dns = udp + 8;
            if (get16(dns) != id) continue;
            int qd = get16(dns + 4), an = get16(dns + 6);
            int o = 12;
            for (int i = 0; i < qd; i++) { while (dns[o]) o += dns[o] + 1; o += 1 + 4; }
            for (int i = 0; i < an; i++) {
                if ((dns[o] & 0xC0) == 0xC0) o += 2; else { while (dns[o]) o += dns[o] + 1; o += 1; }
                uint16_t type = get16(dns + o); uint16_t rdl = get16(dns + o + 8);
                o += 10;
                if (type == 1 && rdl == 4) { *ip = get32(dns + o); return 1; }
                o += rdl;
            }
        }
    }
    return 0;
}

/* ===== minimal TCP client ===== */
static uint32_t g_snd, g_rcv, g_dstip;
static uint16_t g_lport, g_dport;

static int tcp_send(uint8_t flags, const uint8_t *data, int dlen) {
    uint8_t seg[1600];
    put16(seg, g_lport); put16(seg + 2, g_dport);
    put32(seg + 4, g_snd); put32(seg + 8, g_rcv);
    seg[12] = 0x50; seg[13] = flags; put16(seg + 14, 64240);
    put16(seg + 16, 0); put16(seg + 18, 0);
    if (dlen) kmemcpy(seg + 20, data, dlen);
    /* checksum with pseudo-header */
    uint8_t ph[12];
    put32(ph, g_ip); put32(ph + 4, g_dstip); ph[8] = 0; ph[9] = IP_TCP; put16(ph + 10, (uint16_t)(20 + dlen));
    uint32_t sum = 0;
    for (int i = 0; i < 12; i += 2) sum += (ph[i] << 8) | ph[i + 1];
    uint16_t c = checksum(seg, 20 + dlen, sum);
    put16(seg + 16, c);
    return ip_send(g_dstip, IP_TCP, seg, 20 + dlen);
}

/* wait for a TCP segment for our connection; returns payload offset/len via out */
static int tcp_recv(uint8_t **payload, int *plen, uint8_t *flags, uint32_t *seq, uint32_t *ackn, uint64_t deadline) {
    uint16_t len;
    while (rx_frame(g_frame, &len, deadline)) {
        if (get16(g_frame + 12) != ETH_IP || g_frame[23] != IP_TCP) continue;
        const uint8_t *ip = g_frame + 14;
        int ihl = (ip[0] & 0x0F) * 4;
        const uint8_t *tcp = ip + ihl;
        if (get16(tcp) != g_dport || get16(tcp + 2) != g_lport) continue;
        if (get32(ip + 12) != g_dstip) continue;
        int total = get16(ip + 2);
        int thl = (tcp[12] >> 4) * 4;
        *seq = get32(tcp + 4); *ackn = get32(tcp + 8); *flags = tcp[13];
        *plen = total - ihl - thl;
        *payload = (uint8_t *)tcp + thl;
        return 1;
    }
    return 0;
}

/* connect to chost:port, send "GET <target> HTTP/1.0\r\nHost: <hosthdr>...",
 * return the body. `target` is a path (direct) or absolute URL (proxy form). */
static int http_request(const char *chost, int port, const char *target,
                        const char *hosthdr, char *buf, int cap, int *out_len, char *errbuf) {
    if (out_len) *out_len = 0;
    if (!g_ready) { if (errbuf) kstrcpy(errbuf, "no network (DHCP failed)"); return -1; }

    uint32_t ip;
    if (!dns_resolve(chost, &ip)) { if (errbuf) kstrcpy(errbuf, "DNS lookup failed"); return -2; }

    g_dstip = ip; g_dport = (uint16_t)(port ? port : 80);
    g_lport = (uint16_t)(49152 + (pit_ticks_ms() & 0x3FFF));
    g_snd = 0x1000 + (uint32_t)(pit_ticks_ms() & 0xFFFF);
    g_rcv = 0;

    /* handshake: SYN -> SYN/ACK -> ACK */
    tcp_send(0x02, NULL, 0);     /* SYN */
    uint8_t *pl; int pn; uint8_t fl; uint32_t seq, ackn;
    uint64_t deadline = pit_ticks_ms() + 3000;
    int got = 0;
    while (tcp_recv(&pl, &pn, &fl, &seq, &ackn, deadline)) {
        if ((fl & 0x12) == 0x12) { g_rcv = seq + 1; g_snd = ackn; got = 1; break; }  /* SYN+ACK */
    }
    if (!got) { if (errbuf) kstrcpy(errbuf, "connect timed out"); return -3; }
    tcp_send(0x10, NULL, 0);     /* ACK */

    /* send request */
    char req[1200];
    int n = 0;
    const char *m1 = "GET ";
    for (int i = 0; m1[i]; i++) req[n++] = m1[i];
    const char *pp = (target && target[0]) ? target : "/";
    for (int i = 0; pp[i] && n < 900; i++) req[n++] = pp[i];
    const char *m2 = " HTTP/1.0\r\nHost: ";
    for (int i = 0; m2[i]; i++) req[n++] = m2[i];
    for (int i = 0; hosthdr[i] && n < 1100; i++) req[n++] = hosthdr[i];
    const char *m3 = "\r\nUser-Agent: Mozilla/5.0 (Osmium)\r\nConnection: close\r\n\r\n";
    for (int i = 0; m3[i]; i++) req[n++] = m3[i];
    req[n] = 0;
    tcp_send(0x18, (const uint8_t *)req, n);   /* PSH+ACK */
    g_snd += n;

    /* receive response (large: holds a rendered page image) */
    static char raw[2800000];
    int total = 0;
    deadline = pit_ticks_ms() + 25000;   /* tolerate slow server-side render */
    int done = 0;
    while (!done && pit_ticks_ms() < deadline) {
        if (!tcp_recv(&pl, &pn, &fl, &seq, &ackn, deadline)) break;
        if (pn > 0 && seq == g_rcv) {
            int copy = pn;
            if (total + copy > (int)sizeof(raw)) copy = (int)sizeof(raw) - total;
            kmemcpy(raw + total, pl, copy);
            total += copy;
            g_rcv += pn;
            /* ACK every segment: paces the sender so it never out-runs our small
             * RX ring (a burst would overflow it). Slower but reliable. */
            tcp_send(0x10, NULL, 0);
            deadline = pit_ticks_ms() + 6000;
        } else if (pn > 0) {
            tcp_send(0x10, NULL, 0);              /* out of order -> dup-ACK */
        }
        if (fl & 0x01) {                          /* FIN */
            g_rcv += 1;
            tcp_send(0x10, NULL, 0);
            tcp_send(0x11, NULL, 0);              /* our FIN+ACK */
            done = 1;
        }
    }
    raw[total < (int)sizeof(raw) ? total : (int)sizeof(raw) - 1] = 0;
    if (total == 0) { if (errbuf) kstrcpy(errbuf, "no response"); return -4; }

    /* parse status + body */
    int status = 0;
    if (total > 12) {
        int sp = 0; while (sp < total && raw[sp] != ' ') sp++;
        if (sp + 3 < total) status = (raw[sp+1]-'0')*100 + (raw[sp+2]-'0')*10 + (raw[sp+3]-'0');
    }
    int bi = 0;
    for (int i = 0; i + 3 < total; i++)
        if (raw[i]=='\r'&&raw[i+1]=='\n'&&raw[i+2]=='\r'&&raw[i+3]=='\n') { bi = i + 4; break; }
    int blen = total - bi;
    if (blen > cap - 1) blen = cap - 1;
    if (blen < 0) blen = 0;
    kmemcpy(buf, raw + bi, blen);
    buf[blen] = 0;
    if (out_len) *out_len = blen;
    return status ? status : 200;
}

static char low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
static int has_scheme(const char *u) {
    return (low(u[0])=='h'&&low(u[1])=='t'&&low(u[2])=='t'&&low(u[3])=='p') &&
           (u[4]==':' || (low(u[4])=='s' && u[5]==':'));
}

/* split url -> https?, host, port, path */
static int url_split(const char *url, int *https, char *host, int hcap, int *port, char *path, int pcap) {
    *https = 0; *port = 0;
    const char *p = url;
    if (has_scheme(url)) {
        const char *q = p + 4;
        if (low(q[0]) == 's') { *https = 1; q++; }
        if (q[0]==':'&&q[1]=='/'&&q[2]=='/') p = q + 3;
    } else {
        *https = 1;                 /* bare host -> https */
    }
    int hi = 0;
    while (*p && *p!='/' && *p!=':' && hi<hcap-1) host[hi++]=*p++;
    host[hi]=0;
    if (*p==':') { p++; int v=0; while(*p>='0'&&*p<='9'){v=v*10+(*p-'0');p++;} *port=v; }
    int pi=0; path[pi++]='/'; if (*p=='/') p++;
    while (*p && pi<pcap-1) path[pi++]=*p++;
    path[pi]=0;
    if (!*port) *port = *https ? 443 : 80;
    return hi>0;
}

int net_fetch(const char *url, char *buf, int cap, int *out_len, char *errbuf, int errcap) {
    (void)errcap;
    int https, port; char host[160], path[1024];
    if (!url_split(url, &https, host, sizeof host, &port, path, sizeof path)) {
        if (errbuf) kstrcpy(errbuf, "bad URL"); return -10;
    }
    if (https) {
        /* the kernel has no TLS: send an absolute-URL GET to the host proxy */
        char absurl[1100]; int o = 0;
        if (!has_scheme(url)) { const char *s="https://"; for (int i=0;s[i];i++) absurl[o++]=s[i]; }
        for (int i=0; url[i] && o<1098; i++) absurl[o++]=url[i];
        absurl[o]=0;
        return http_request("10.0.2.2", 8080, absurl, host, buf, cap, out_len, errbuf);
    }
    return http_request(host, port, path, host, buf, cap, out_len, errbuf);
}

int net_available(void) { return g_ready; }

static void log_ip(const char *label, uint32_t ip) {
    serial_puts(label);
    serial_putdec((ip >> 24) & 0xFF); serial_puts(".");
    serial_putdec((ip >> 16) & 0xFF); serial_puts(".");
    serial_putdec((ip >> 8) & 0xFF); serial_puts(".");
    serial_putdec(ip & 0xFF); serial_puts("\n");
}

void net_baremetal_init(uint64_t hhdm) {
    if (!e1000_init(hhdm)) { serial_puts("net: no NIC, networking disabled\n"); return; }
    e1000_get_mac(g_mac);
    if (!dhcp_run()) { serial_puts("net: DHCP failed\n"); return; }
    log_ip("net: ip   ", g_ip);
    log_ip("net: gw   ", g_gw);
    log_ip("net: dns  ", g_dns);
    uint8_t m[6];
    if (arp_resolve(g_gw, m)) serial_puts("net: gateway ARP ok\n");
    g_ready = 1;
    serial_puts("net: ready\n");

    /* boot connectivity self-test (logs to serial; harmless if offline) */
    {
        static char body[4096];
        int blen = 0; char err[96]; err[0] = 0;
        int code = net_fetch("http://example.com", body, sizeof(body), &blen, err, sizeof(err));
        serial_puts("net: GET http://example.com -> ");
        if (code < 0) { serial_puts("error: "); serial_puts(err); serial_puts("\n"); }
        else { serial_puts("HTTP "); serial_putdec(code); serial_puts(", ");
               serial_putdec(blen); serial_puts(" bytes\n"); }
    }
}
