#!/usr/bin/env python3
"""Verify the frame contract of the e-ink frame service without hardware.

Downloads a framebuffer, checks its size, the declared hash and the bit values,
then decodes it to a PNG preview so a human can compare it with the panel.

Usage (Windows PowerShell):
    $env:EINK_TOKEN = '...'
    python tools/verify_frame.py
    python tools/verify_frame.py --endpoint /frame.bin --out tools/preview.png

Only the Python standard library is used: no Pillow, no requests.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
import time
import urllib.error
import urllib.request
import zlib

DEFAULT_BASE = "https://e-ink.vaoi.cloud"
USER_AGENT = "eink-frame/1.0"  # Cloudflare rejects some default agents with 403
WIDTH, HEIGHT = 800, 480


def png_bytes(width: int, height: int, gray: bytearray) -> bytes:
    """Encode 8-bit grayscale pixels as a PNG (color type 0)."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type: none
        raw.extend(gray[y * width:(y + 1) * width])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )


def decode_1bit(data: bytes, width: int, height: int) -> bytearray:
    """Contract: row-major, MSB first, bit 1 = white, bit 0 = black."""
    out = bytearray(width * height)
    stride = width // 8
    for y in range(height):
        row = y * stride
        base = y * width
        for xb in range(stride):
            byte = data[row + xb]
            for bit in range(8):
                # MSB first: bit 7 is the leftmost pixel.
                out[base + xb * 8 + bit] = 255 if (byte >> (7 - bit)) & 1 else 0
    return out


def decode_4bit(data: bytes, width: int, height: int) -> bytearray:
    """Contract: 2 pixels per byte, high nibble = left pixel, 0 = black, 15 = white."""
    out = bytearray(width * height)
    stride = width // 2
    for y in range(height):
        row = y * stride
        base = y * width
        for xb in range(stride):
            byte = data[row + xb]
            out[base + xb * 2] = (byte >> 4) * 17
            out[base + xb * 2 + 1] = (byte & 0x0F) * 17
    return out


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def fetch(url: str, token: str | None, timeout: float = 20.0) -> tuple[bytes, dict[str, str]]:
    headers = {"User-Agent": USER_AGENT, "Accept-Encoding": "identity"}
    if token:
        headers["X-Auth-Token"] = token
    request = urllib.request.Request(url, headers=headers)
    opener = urllib.request.build_opener(NoRedirect)
    with opener.open(request, timeout=timeout) as response:
        if response.status != 200:
            raise ValueError(f"unexpected HTTP {response.status}")
        return response.read(WIDTH * HEIGHT // 2 + 1), {k.lower(): v for k, v in response.headers.items()}


def validate_frame(data: bytes, headers: dict[str, str]) -> tuple[int, str]:
    if headers.get("x-frame-width") != str(WIDTH) or headers.get("x-frame-height") != str(HEIGHT):
        raise ValueError("expected declared dimensions of 800x480")
    bits_header = headers.get("x-frame-bits")
    if bits_header not in ("1", "4"):
        raise ValueError("missing or unsupported X-Frame-Bits")
    bits = int(bits_header)
    expected = WIDTH * HEIGHT * bits // 8
    if headers.get("content-length") != str(expected) or len(data) != expected:
        raise ValueError(f"Content-Length and received length must both be {expected} (received {len(data)})")
    if (headers.get("content-type", "").lower() != "application/octet-stream" or
            headers.get("content-encoding", "identity").lower() != "identity" or
            "transfer-encoding" in headers):
        raise ValueError("expected a raw octet-stream with no transfer encoding")
    digest = hashlib.sha256(data).hexdigest()
    if headers.get("x-frame-sha256", "").lower() != digest:
        raise ValueError("missing or mismatched X-Frame-Sha256")
    return bits, digest


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify the e-ink frame contract.")
    parser.add_argument("--base", default=os.environ.get("EINK_BASE", DEFAULT_BASE),
                        help=f"service base URL (default: {DEFAULT_BASE})")
    parser.add_argument("--endpoint", default="/frame.bin",
                        choices=["/frame.bin", "/next.bin"],
                        help="frame.bin shows the current photo, next.bin advances it")
    parser.add_argument("--out", default=os.path.join("tools", "preview.png"),
                        help="PNG preview to write (default: tools/preview.png)")
    args = parser.parse_args()

    base = args.base.rstrip("/")
    if not base.startswith("https://"):
        parser.error("use HTTPS to protect the token")

    token = os.environ.get("EINK_TOKEN")
    if not token:
        parser.error("set EINK_TOKEN in the environment")

    try:
        fetch(base + "/health", None)
        try:
            fetch(base + "/frame.bin", None)
        except urllib.error.HTTPError as exc:
            if exc.code != 401:
                raise ValueError(f"unauthenticated /frame.bin returned HTTP {exc.code}, expected 401") from exc
        else:
            raise ValueError("unauthenticated /frame.bin returned HTTP 200; stopping")

        started = time.monotonic()
        data, headers = fetch(base + args.endpoint, token)
        elapsed_ms = (time.monotonic() - started) * 1000
        bits, digest = validate_frame(data, headers)
        gray = decode_1bit(data, WIDTH, HEIGHT) if bits == 1 else decode_4bit(data, WIDTH, HEIGHT)
        levels = set(gray)
        if bits == 1 and not levels <= {0, 255}:
            raise ValueError("unexpected 1-bit pixel levels")
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, "wb") as handle:
            handle.write(png_bytes(WIDTH, HEIGHT, gray))
    except (OSError, ValueError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1

    print(f"PASS: HTTP 200, {WIDTH}x{HEIGHT}, bits={bits}, bytes={len(data)}, "
          f"sha={digest[:8]}, duration={elapsed_ms:.0f} ms")
    print(f"Pixel values: {sorted(levels)}; PNG: {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
