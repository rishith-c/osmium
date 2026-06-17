#!/usr/bin/env python3
"""
Osmium HTTPS proxy.

The bare-metal kernel has no TLS stack, so for https:// it sends an
absolute-URL HTTP/1.0 GET to this proxy (reachable from the guest at
10.0.2.2:8080 via QEMU's user-mode NAT). The proxy performs the real fetch
(HTTP or HTTPS, following redirects) on the host and returns the response.

Started automatically by `make run`. Plain, dependency-free (stdlib only).
"""
import socket
import sys
import threading
import urllib.request

HOST = "127.0.0.1"
PORT = 8080


def fetch(url: str):
    if not url.startswith(("http://", "https://")):
        url = "https://" + url
    req = urllib.request.Request(
        url,
        headers={
            "User-Agent": "Mozilla/5.0 (Osmium)",
            "Accept": "text/html,application/xhtml+xml,*/*",
            "Accept-Encoding": "identity",
        },
    )
    with urllib.request.urlopen(req, timeout=15) as r:
        body = r.read(2_000_000)
        ctype = r.headers.get("Content-Type", "text/html")
        return r.status, ctype, body


def handle(conn: socket.socket):
    try:
        conn.settimeout(8)
        data = b""
        while b"\r\n\r\n" not in data and len(data) < 65536:
            chunk = conn.recv(4096)
            if not chunk:
                break
            data += chunk
        if not data:
            return
        line = data.split(b"\r\n", 1)[0].decode("latin1", "replace")
        parts = line.split(" ")
        if len(parts) < 2:
            return
        url = parts[1]
        try:
            status, ctype, body = fetch(url)
            hdr = (
                f"HTTP/1.0 {status} OK\r\n"
                f"Content-Type: {ctype}\r\n"
                f"Content-Length: {len(body)}\r\n"
                "Connection: close\r\n\r\n"
            ).encode()
            conn.sendall(hdr + body)
            print(f"[proxy] {status} {url} ({len(body)} bytes)", flush=True)
        except Exception as e:  # noqa: BLE001
            msg = f"proxy could not fetch {url}: {e}".encode()
            conn.sendall(
                b"HTTP/1.0 502 Bad Gateway\r\nContent-Type: text/plain\r\n"
                b"Connection: close\r\n\r\n" + msg
            )
            print(f"[proxy] ERROR {url}: {e}", flush=True)
    finally:
        try:
            conn.close()
        except OSError:
            pass


def main():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        s.bind((HOST, PORT))
    except OSError as e:
        print(f"[proxy] cannot bind {HOST}:{PORT}: {e}", file=sys.stderr)
        sys.exit(1)
    s.listen(32)
    print(f"[proxy] osmium-proxy listening on {HOST}:{PORT} "
          f"(guest reaches it at 10.0.2.2:{PORT})", flush=True)
    while True:
        conn, _ = s.accept()
        threading.Thread(target=handle, args=(conn,), daemon=True).start()


if __name__ == "__main__":
    main()
