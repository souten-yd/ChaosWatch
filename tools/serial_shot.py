#!/usr/bin/env python3
"""Grab the LCD of a ChaosWatch device over its serial port and write a PNG.

The firmware (src/hal/ScreenShot.cpp) answers the line "shot" with
    SHOT <w> <h>
    <h lines of w*4 hex digits = one LCD row as big-endian RGB565 per pixel>
    END
Works on the StopWatch (466x466 panel) and the M5Stack CoreS3 (320x240).

usage:
    tools/serial_shot.py /dev/ttyACM0 out.png        # ask the device
    tools/serial_shot.py --file capture.txt out.png  # decode a saved capture (no serial port)
Needs pyserial for the live mode only. Uses PIL when available, else a built-in PNG writer.
"""
import struct
import sys
import time
import zlib


def rgb565_rows_to_rgb(rows, w):
    out = bytearray()
    for r in rows:
        v = bytes.fromhex(r)
        for i in range(0, w * 2, 2):
            c = (v[i] << 8) | v[i + 1]
            out += bytes(((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31))
    return bytes(out)


def write_png(path, w, h, rgb):
    try:
        from PIL import Image
        Image.frombytes("RGB", (w, h), rgb).save(path)
        return
    except ImportError:
        pass

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def parse(lines):
    """lines: iterable of text lines. Returns (w, h, rgb). Lines that do not belong to the dump (logs) are skipped."""
    w = h = None
    rows = []
    for ln in lines:
        ln = ln.strip()
        if w is None:
            if ln.startswith("SHOT "):
                try:
                    _, a, b = ln.split()
                    w, h = int(a), int(b)
                except ValueError:
                    pass
            continue
        if ln == "END":
            break
        if len(ln) == w * 4:
            try:
                int(ln, 16)
            except ValueError:
                continue
            rows.append(ln)
    if w is None or not w:
        raise RuntimeError("no SHOT header received")
    if len(rows) != h:
        raise RuntimeError("expected %d rows, got %d" % (h, len(rows)))
    return w, h, rgb565_rows_to_rgb(rows, w)


def live(port):
    import serial  # pyserial
    with serial.Serial(port, 115200, timeout=2) as s:
        s.reset_input_buffer()
        s.write(b"shot\n")
        deadline = time.time() + 60

        def gen():
            while time.time() < deadline:
                ln = s.readline().decode("ascii", "replace")
                if ln:
                    yield ln
                    if ln.strip() == "END":
                        return
        return parse(gen())


def main(argv):
    if len(argv) == 4 and argv[1] == "--file":
        with open(argv[2], errors="replace") as f:
            w, h, rgb = parse(f)
        out = argv[3]
    elif len(argv) == 3:
        w, h, rgb = live(argv[1])
        out = argv[2]
    else:
        print(__doc__)
        return 2
    write_png(out, w, h, rgb)
    print("wrote %s (%dx%d)" % (out, w, h))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
