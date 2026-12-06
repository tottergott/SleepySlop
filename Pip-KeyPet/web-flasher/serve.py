#!/usr/bin/env python3
"""Local HTTP server for the standalone Pip Web Flasher (no Git/GitHub required)."""
import argparse
import functools
import http.server
import os
import socket
import sys
import threading
import webbrowser


class NoCacheHandler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        super().end_headers()

    def log_message(self, format, *args):
        sys.stderr.write(f"[web-flasher] {self.address_string()} - {format % args}\n")


def find_free_port(host: str, preferred: int) -> int:
    for p in [preferred, *range(preferred + 1, preferred + 20)]:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            if s.connect_ex((host, p)) != 0:
                return p
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind((host, 0))
        return s.getsockname()[1]


def main() -> int:
    parser = argparse.ArgumentParser(description="Serve Pip Web Flasher locally.")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-open", action="store_true", help="Do not open browser automatically")
    args = parser.parse_args()

    web_dir = os.path.dirname(os.path.abspath(__file__))
    port = find_free_port(args.host, args.port)
    handler = functools.partial(NoCacheHandler, directory=web_dir)
    server = http.server.ThreadingHTTPServer((args.host, port), handler)
    url = f"http://localhost:{port}/"
    print(f"Pip Web Flasher listening at {url} (serving {web_dir})", flush=True)

    if not args.no_open:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping Pip Web Flasher...", flush=True)
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
