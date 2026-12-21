#!/usr/bin/env python3
"""Gusto Crosstalk relay server.

Plain TCP, line-based, no dependencies. Run this on any machine the Gusto
clients can reach (a home PC, a small VPS, ...), then in game:

    /gusto ct relay <host>:<port>
    /gusto ct on
    /ct hello other servers

Protocol (UTF-8/ASCII lines, newline terminated):
    client -> relay   XT1 HELLO <server-shortname|-> <playername>
    client -> relay   XT1 MSG <server-shortname|-> <playername> <text...>
    relay  -> others  XT1 MSG lines are broadcast verbatim to every other
                      connected client. HELLO lines are only logged.

The relay is a dumb broadcast hub: it does not store messages, authenticate
clients, or know anything about EverQuest servers. Anyone who can reach the
port can join, so only expose it to people you trust or on a private network.
"""

import argparse
import socketserver
import threading
import time

CLIENTS = set()
LOCK = threading.Lock()


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        peer = f"{self.client_address[0]}:{self.client_address[1]}"
        with LOCK:
            CLIENTS.add(self.request)
        print(f"[{time.strftime('%H:%M:%S')}] connected {peer}", flush=True)
        try:
            for raw in self.rfile:
                line = raw.decode("utf-8", "replace").rstrip("\r\n")
                if not line:
                    continue
                print(f"[{time.strftime('%H:%M:%S')}] {peer} {line[:160]}", flush=True)
                if line.startswith("XT1 MSG "):
                    data = (line + "\n").encode("utf-8", "replace")
                    with LOCK:
                        targets = [c for c in CLIENTS if c is not self.request]
                    for sock in targets:
                        try:
                            sock.sendall(data)
                        except OSError:
                            pass
        except (ConnectionError, OSError):
            pass
        finally:
            with LOCK:
                CLIENTS.discard(self.request)
            print(f"[{time.strftime('%H:%M:%S')}] disconnected {peer}", flush=True)


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    parser = argparse.ArgumentParser(description="Gusto Crosstalk relay server")
    parser.add_argument("--host", default="0.0.0.0", help="bind address (default 0.0.0.0)")
    parser.add_argument("--port", type=int, default=5999, help="listen port (default 5999)")
    args = parser.parse_args()
    with Server((args.host, args.port), Handler) as server:
        print(f"Crosstalk relay listening on {args.host}:{args.port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
