#!/usr/bin/env python3
"""
Osmium host proxy.

Two jobs, both because the kernel has neither TLS nor a web engine:

1. TLS termination (text mode): an absolute-URL HTTP/1.0 GET
   ("GET https://example.com/ ...") is fetched here (HTTP/HTTPS + redirects)
   and returned as plain HTTP.

2. Remote rendering (image mode): "GET /render/<W>/<H>/<SY>/<url> ..." drives a
   real headless Chromium (Playwright), scrolls to <SY>, screenshots a <W>x<H>
   viewport, and returns
       OSIMG <W> <H>\n   followed by   W*H*3 raw RGB bytes
   which the OS blits directly. The kernel can't run Chromium, but it can show
   what Chromium renders here (a cloud/remote-browser model).

Reachable from the guest at 10.0.2.2:8080 via QEMU user-mode NAT.
Playwright's sync API is single-thread-bound, so ALL rendering happens on one
dedicated worker thread fed by a queue; connection threads just enqueue + wait.
"""
import io
import queue
import socket
import sys
import threading
import urllib.request

HOST = "127.0.0.1"
PORT = 8080

_render_q = queue.Queue()
_render_thread = None
_render_ok = None


def _render_worker():
    global _render_ok
    try:
        from playwright.sync_api import sync_playwright
        from PIL import Image
        pw = sync_playwright().start()
        browser = pw.chromium.launch(args=["--no-sandbox", "--disable-gpu"])
        _render_ok = True
        print("[proxy] rendering engine ready (Chromium via Playwright)", flush=True)
    except Exception as e:  # noqa: BLE001
        _render_ok = False
        print(f"[proxy] rendering unavailable: {e}", flush=True)
        # drain queue with errors so callers don't hang
        while True:
            _url, _W, _H, _SY, holder, ev = _render_q.get()
            holder["err"] = "rendering engine not installed"
            ev.set()

    while True:
        url, W, H, SY, holder, ev = _render_q.get()
        try:
            if not url.startswith(("http://", "https://")):
                url = "https://" + url
            page = browser.new_page(viewport={"width": W, "height": H},
                                    device_scale_factor=1)
            try:
                page.goto(url, wait_until="domcontentloaded", timeout=20000)
                page.wait_for_timeout(1400)
                if SY:
                    page.evaluate(f"window.scrollTo(0,{SY})")
                    page.wait_for_timeout(250)
                png = page.screenshot(full_page=False)
            finally:
                page.close()
            im = Image.open(io.BytesIO(png)).convert("RGB")
            if im.size != (W, H):
                im = im.resize((W, H))
            holder["rgb"] = im.tobytes()
        except Exception as e:  # noqa: BLE001
            holder["err"] = str(e)
        ev.set()


def ensure_render():
    global _render_thread
    if _render_thread is None:
        _render_thread = threading.Thread(target=_render_worker, daemon=True)
        _render_thread.start()


def render(url, W, H, SY):
    ensure_render()
    holder, ev = {}, threading.Event()
    _render_q.put((url, W, H, SY, holder, ev))
    if not ev.wait(timeout=45):
        raise RuntimeError("render timeout")
    if "rgb" in holder:
        return holder["rgb"]
    raise RuntimeError(holder.get("err", "render failed"))


def fetch_text(url):
    if not url.startswith(("http://", "https://")):
        url = "https://" + url
    req = urllib.request.Request(url, headers={
        "User-Agent": "Mozilla/5.0 (Osmium)",
        "Accept": "text/html,application/xhtml+xml,*/*",
        "Accept-Encoding": "identity",
    })
    with urllib.request.urlopen(req, timeout=15) as r:
        return r.status, r.headers.get("Content-Type", "text/html"), r.read(2_000_000)


def handle(conn):
    try:
        conn.settimeout(60)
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
        target = parts[1]

        if target.startswith("/render/"):
            try:
                w_s, h_s, sy_s, url = target[len("/render/"):].split("/", 3)
                W, H, SY = int(w_s), int(h_s), int(sy_s)
                W = max(64, min(W, 1024)); H = max(64, min(H, 2048))
                rgb = render(url, W, H, SY)
                body = (f"OSIMG {W} {H}\n").encode() + rgb
                hdr = (f"HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\n"
                       f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n").encode()
                conn.sendall(hdr + body)
                print(f"[proxy] render {W}x{H}@{SY} {url} ({len(rgb)} bytes)", flush=True)
            except Exception as e:  # noqa: BLE001
                msg = f"render error: {e}".encode()
                conn.sendall(b"HTTP/1.0 502 Bad Gateway\r\nConnection: close\r\n\r\n" + msg)
                print(f"[proxy] render ERROR {target}: {e}", flush=True)
            return

        try:
            status, ctype, body = fetch_text(target)
            hdr = (f"HTTP/1.0 {status} OK\r\nContent-Type: {ctype}\r\n"
                   f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n").encode()
            conn.sendall(hdr + body)
            print(f"[proxy] {status} {target} ({len(body)} bytes)", flush=True)
        except Exception as e:  # noqa: BLE001
            msg = f"proxy could not fetch {target}: {e}".encode()
            conn.sendall(b"HTTP/1.0 502 Bad Gateway\r\nContent-Type: text/plain\r\n"
                         b"Connection: close\r\n\r\n" + msg)
            print(f"[proxy] ERROR {target}: {e}", flush=True)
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
    print(f"[proxy] osmium-proxy on {HOST}:{PORT} (guest: 10.0.2.2:{PORT})", flush=True)
    ensure_render()  # pre-warm Chromium on its dedicated thread
    while True:
        conn, _ = s.accept()
        threading.Thread(target=handle, args=(conn,), daemon=True).start()


if __name__ == "__main__":
    main()
