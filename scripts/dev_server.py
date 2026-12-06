#!/usr/bin/env python3
"""
Local loopback development server for Fade To Black Remaster (WebAssembly).
Serves build-web/ and, when --datapath is provided, streams the user's own local
PC DOS Fade to Black files directly on 127.0.0.1 via /api/local-info and
/api/local-bundle so localhost launches automatically without browsing.
No game assets are ever copied into the repository or build-web/.
"""

import argparse
import json
import mimetypes
import os
import struct
import sys
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

mimetypes.add_type("application/wasm", ".wasm")
mimetypes.add_type("application/octet-stream", ".sf2")

SKIP_EXTS = {".exe", ".dll", ".com", ".bat", ".pif", ".ico", ".bmp", ".doc", ".hlp", ".cnt", ".gid", ".tmp", ".cin"}


def find_game_root(base_dir: str) -> str:
    if not base_dir or not os.path.isdir(base_dir):
        return ""
    for root, dirs, files in os.walk(base_dir):
        for d in dirs:
            if d.lower() == "data":
                data_path = os.path.join(root, d)
                try:
                    if any(f.lower() == "player.ini" for f in os.listdir(data_path)):
                        return root
                except OSError:
                    pass
    return ""


def collect_game_files(game_root: str):
    items = []
    total_bytes = 0
    for root, _, files in os.walk(game_root):
        for fname in files:
            ext = os.path.splitext(fname)[1].lower()
            if ext in SKIP_EXTS:
                continue
            full = os.path.join(root, fname)
            rel = os.path.relpath(full, game_root).replace("\\", "/")
            try:
                sz = os.path.getsize(full)
            except OSError:
                continue
            items.append((rel, full, sz))
            total_bytes += sz
    return items, total_bytes


def make_handler(web_dir: str, game_root: str):
    class F2BDevHandler(SimpleHTTPRequestHandler):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, directory=web_dir, **kwargs)

        def end_headers(self):
            self.send_header("Cache-Control", "no-store, must-revalidate")
            super().end_headers()

        def do_GET(self):
            clean_path = self.path.split("?", 1)[0]
            if clean_path == "/api/local-info":
                if not game_root:
                    payload = json.dumps({"available": False}).encode("utf-8")
                else:
                    items, total_bytes = collect_game_files(game_root)
                    payload = json.dumps({
                        "available": True,
                        "fileCount": len(items),
                        "totalBytes": total_bytes,
                        "label": os.path.basename(game_root),
                    }).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(payload)))
                self.end_headers()
                self.wfile.write(payload)
                return

            if clean_path == "/api/local-bundle":
                if not game_root:
                    self.send_error(404, "No local game data path configured")
                    return
                items, _ = collect_game_files(game_root)
                total_len = 8  # magic 'F2BP' + uint32 count
                encoded = []
                for rel, full, sz in items:
                    rel_b = rel.encode("utf-8")
                    encoded.append((rel_b, full, sz))
                    total_len += 4 + len(rel_b) + 4 + sz

                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(total_len))
                self.end_headers()
                self.wfile.write(b"F2BP")
                self.wfile.write(struct.pack("<I", len(encoded)))
                for rel_b, full, sz in encoded:
                    self.wfile.write(struct.pack("<I", len(rel_b)))
                    self.wfile.write(rel_b)
                    self.wfile.write(struct.pack("<I", sz))
                    with open(full, "rb") as fp:
                        remaining = sz
                        while remaining > 0:
                            chunk = fp.read(min(65536, remaining))
                            if not chunk:
                                break
                            self.wfile.write(chunk)
                            remaining -= len(chunk)
                return

            super().do_GET()

        def log_message(self, fmt, *args):
            # Keep stdout quiet except errors
            if args and str(args[1]).startswith(("4", "5")):
                super().log_message(fmt, *args)

    return F2BDevHandler


def main():
    parser = argparse.ArgumentParser(description="Fade To Black Remaster local WebAssembly server")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--webdir", required=True)
    parser.add_argument("--datapath", default="")
    args = parser.parse_args()

    game_root = find_game_root(args.datapath)
    if game_root:
        print(f"Local game data detected: {game_root}", flush=True)
    else:
        print("No local --datapath found; web launcher will prompt to browse/drop files.", flush=True)

    server = ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(args.webdir, game_root))
    print(f"Serving Fade To Black WebAssembly at http://localhost:{args.port}/", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
