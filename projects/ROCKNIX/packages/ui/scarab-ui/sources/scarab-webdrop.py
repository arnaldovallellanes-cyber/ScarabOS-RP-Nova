#!/usr/bin/env python3
"""
ScarabOS WebDrop — Lightweight Streaming Wireless ROM & BIOS Importer for Retroid Pocket Nova.
Runs on port 8080 over local Wi-Fi so users can drag-and-drop ROMs from phone or PC
straight into /storage/roms/<system> with zero external dependencies and Python 3.13+ support.
"""
import html
import http.server
import os
import re
import socketserver
import sys

ROMS_ROOT = os.environ.get("SCARAB_ROMS_ROOT", "/storage/roms")
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
if len(sys.argv) > 2:
    ROMS_ROOT = sys.argv[2]

SYSTEMS = [
    ("ps2", "PlayStation 2 (ARMSX2)"),
    ("switch", "Nintendo Switch (Eden)"),
    ("gamecube", "GameCube (Dolphin)"),
    ("wii", "Nintendo Wii (Dolphin)"),
    ("wiiu", "Wii U (Cemu)"),
    ("ps3", "PlayStation 3 (RPCS3)"),
    ("xbox", "Xbox (Xemu)"),
    ("3ds", "Nintendo 3DS (Azahar)"),
    ("psvita", "PS Vita (Vita3K-Plus)"),
    ("psp", "PSP (PPSSPP)"),
    ("dreamcast", "Dreamcast (Flycast)"),
    ("saturn", "Sega Saturn"),
    ("n64", "Nintendo 64 (Gopher64)"),
    ("nds", "Nintendo DS (melonDS)"),
    ("psx", "PlayStation 1 (DuckStation)"),
    ("snes", "Super Nintendo (SNES)"),
    ("gba", "Game Boy Advance"),
    ("genesis", "Sega Genesis / Mega Drive"),
    ("nes", "Nintendo NES"),
    ("gbc", "Game Boy / Color"),
    ("pcengine", "PC Engine / TG-16"),
    ("arcade", "Arcade (FBNeo / MAME)"),
    ("neogeo", "SNK Neo Geo"),
    ("ports", "PortMaster (.sh)"),
    ("bios", "BIOS Files (/storage/roms/bios)"),
    ("bios/switch", "Switch Keys (prod.keys / title.keys)"),
]

ALLOWED_SYSTEMS = {k for k, _ in SYSTEMS}

HTML_PAGE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ScarabOS WebDrop // RP Nova</title>
<style>
  body { background:#000; color:#f4f4f8; font-family:system-ui,sans-serif; margin:0; padding:24px; }
  .card { max-width:680px; margin:0 auto; background:#12101a; border:1px solid #9d4edd; border-radius:14px; padding:24px; box-shadow:0 0 28px rgba(157,78,221,.22); }
  h1 { margin:0 0 6px; color:#fff; letter-spacing:1px; }
  .sub { color:#a855f7; font-size:13px; margin-bottom:20px; }
  label { display:block; font-size:12px; color:#a1a1b5; margin:14px 0 6px; text-transform:uppercase; font-weight:700; }
  select, input[type=file] { width:100%; padding:12px; background:#09090d; color:#fff; border:1px solid #35304a; border-radius:8px; box-sizing:border-box; }
  button { margin-top:18px; width:100%; padding:14px; background:#9d4edd; color:#fff; border:none; border-radius:8px; font-weight:800; font-size:15px; cursor:pointer; }
  button:hover { background:#7b2cbf; }
  .msg { margin-top:16px; padding:12px; border-radius:8px; background:#14281f; border:1px solid #52b788; color:#95d5b2; }
  .err { margin-top:16px; padding:12px; border-radius:8px; background:#2b1218; border:1px solid #ef476f; color:#ff9eb5; }
  .list { margin-top:20px; font-size:13px; color:#b8b8cc; }
  code { color:#00e5ff; }
</style>
</head>
<body>
<div class="card">
  <h1>SCARAB OS // WEBDROP</h1>
  <div class="sub">Retroid Pocket Nova Wireless ROM &amp; BIOS Importer</div>
  <form method="POST" enctype="multipart/form-data">
    <label for="system">Target Console / Folder</label>
    <select name="system" id="system">__OPTIONS__</select>
    <label for="files">Select ROM / BIOS Files (Multiple Allowed)</label>
    <input type="file" name="files" id="files" multiple required>
    <button type="submit">UPLOAD TO RETROID POCKET NOVA</button>
  </form>
  __BANNER__
  <div class="list">Target root: <code>__ROOT__</code></div>
</div>
</body>
</html>
"""


class BoundedStream:
    """Reads at most `remaining` bytes from an underlying stream."""

    def __init__(self, stream, remaining):
        self._stream = stream
        self.remaining = remaining

    def read(self, n=65536):
        if self.remaining <= 0:
            return b""
        chunk = self._stream.read(min(n, self.remaining))
        self.remaining -= len(chunk)
        return chunk


def parse_multipart_streaming(stream, content_length, boundary_bytes, dest_resolver):
    """
    Pure-Python streaming multipart/form-data parser (Python 3.13+ safe, low RAM for multi-GB ROMs).
    Returns (target_system, list_of_saved_filenames).
    """
    reader = BoundedStream(stream, content_length)
    delim = b"--" + boundary_bytes
    tail_delim = b"\r\n" + delim
    buf = b""
    eof = False

    def fill(min_bytes):
        nonlocal buf, eof
        while not eof and len(buf) < min_bytes:
            chunk = reader.read(256 * 1024)
            if not chunk:
                eof = True
                break
            buf += chunk

    # Advance to first boundary
    fill(len(delim) + 4)
    idx = buf.find(delim)
    if idx < 0:
        return "snes", []
    buf = buf[idx + len(delim):]

    target = "snes"
    saved = []

    while True:
        fill(4)
        if buf.startswith(b"--"):
            break
        if buf.startswith(b"\r\n"):
            buf = buf[2:]
        elif buf.startswith(b"\n"):
            buf = buf[1:]

        # Read part headers until \r\n\r\n
        while True:
            hdr_end = buf.find(b"\r\n\r\n")
            if hdr_end >= 0:
                break
            if eof:
                return target, saved
            fill(len(buf) + 4096)

        hdr_text = buf[:hdr_end].decode("utf-8", errors="replace")
        buf = buf[hdr_end + 4:]

        name_m = re.search(r'name="([^"]+)"', hdr_text)
        file_m = re.search(r'filename="([^"]*)"', hdr_text)
        field_name = name_m.group(1) if name_m else ""
        raw_filename = file_m.group(1) if file_m else None

        out_file = None
        safe_name = None
        field_buf = bytearray()

        if raw_filename is not None and raw_filename != "":
            safe_name = os.path.basename(raw_filename.replace("\\", "/"))
            if safe_name and not safe_name.startswith("."):
                dest_dir = dest_resolver(target)
                os.makedirs(dest_dir, exist_ok=True)
                out_file = open(os.path.join(dest_dir, safe_name), "wb")

        keep = len(tail_delim) + 4
        try:
            while True:
                pos = buf.find(tail_delim)
                if pos >= 0:
                    data = buf[:pos]
                    if out_file is not None:
                        out_file.write(data)
                    elif field_name == "system":
                        field_buf.extend(data)
                    buf = buf[pos + len(tail_delim):]
                    break

                if eof:
                    if out_file is not None:
                        out_file.write(buf)
                    elif field_name == "system":
                        field_buf.extend(buf)
                    buf = b""
                    break

                if len(buf) > keep:
                    flush_n = len(buf) - keep
                    if out_file is not None:
                        out_file.write(buf[:flush_n])
                    elif field_name == "system" and len(field_buf) < 256:
                        field_buf.extend(buf[:flush_n])
                    buf = buf[flush_n:]
                fill(keep + 65536)
        finally:
            if out_file is not None:
                out_file.close()
                saved.append(safe_name)

        if field_name == "system":
            val = field_buf.decode("utf-8", errors="replace").strip()
            if val in ALLOWED_SYSTEMS:
                target = val

    return target, saved


class WebDropHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _render(self, banner=""):
        opts = "".join(
            f'<option value="{html.escape(k)}">{html.escape(v)} (/storage/roms/{html.escape(k)})</option>'
            for k, v in SYSTEMS
        )
        body = (
            HTML_PAGE
            .replace("__OPTIONS__", opts)
            .replace("__BANNER__", banner)
            .replace("__ROOT__", html.escape(ROMS_ROOT))
            .encode("utf-8")
        )
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self._render()

    def do_POST(self):
        ctype = self.headers.get("Content-Type", "")
        m = re.search(r"boundary=(?:\"([^\"]+)\"|([^;\s]+))", ctype)
        if "multipart/form-data" not in ctype or not m:
            self._render('<div class="err">Invalid multipart upload request.</div>')
            return
        boundary = (m.group(1) or m.group(2)).encode("ascii", errors="ignore")
        content_length = int(self.headers.get("Content-Length", "0") or "0")
        if content_length <= 0:
            self._render('<div class="err">Empty upload payload.</div>')
            return

        target, saved = parse_multipart_streaming(
            self.rfile,
            content_length,
            boundary,
            lambda sys_dir: os.path.join(ROMS_ROOT, sys_dir),
        )

        if saved:
            banner = (
                f'<div class="msg">Uploaded {len(saved)} file(s) to '
                f'<code>/storage/roms/{html.escape(target)}</code>: '
                + ", ".join(html.escape(s) for s in saved[:8])
                + "</div>"
            )
        else:
            banner = '<div class="err">No valid files uploaded.</div>'
        self._render(banner)


class ThreadingWebDropServer(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True
    daemon_threads = True


if __name__ == "__main__":
    with ThreadingWebDropServer(("0.0.0.0", PORT), WebDropHandler) as httpd:
        httpd.serve_forever()
