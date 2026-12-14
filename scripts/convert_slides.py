#!/usr/bin/env python3
"""Offline center-crop and convert source PNGs to panel-sized RGB565 SPIFFS assets.

Usage: python3 scripts/convert_slides.py SOURCE_DIR data/slides
SOURCE_DIR must contain the filenames listed in SLIDES below.
Requires macOS sips; image conversion is performed on the host, never on the ESP32.
"""

import argparse
import pathlib
import re
import struct
import subprocess
import tempfile

WIDTH = 368
HEIGHT = 448
SLIDES = (
    "sports_car.png",
    "luxury_car.png",
    "modern_tower.png",
    "modern_house.png",
    "rose.png",
    "cherry_blossoms.png",
    "smile_characters.png",
)
BAYER4 = (
    (0, 8, 2, 10),
    (12, 4, 14, 6),
    (3, 11, 1, 9),
    (15, 7, 13, 5),
)


def dimensions(path):
    out = subprocess.check_output(["sips", "-g", "pixelWidth", "-g", "pixelHeight", str(path)], text=True)
    values = [int(v) for v in re.findall(r"pixel(?:Width|Height):\s*(\d+)", out)]
    if len(values) != 2:
        raise ValueError("could not read dimensions: " + str(path))
    return values[0], values[1]


def crop_and_bmp(source, tempdir):
    width, height = dimensions(source)
    if width * HEIGHT > height * WIDTH:
        crop_width = round(height * WIDTH / HEIGHT)
        left = (width - crop_width) // 2
        crop_args = ["-c", str(height), str(crop_width), "--cropOffset", "0", str(left)]
    else:
        crop_height = round(width * HEIGHT / WIDTH)
        top = (height - crop_height) // 2
        crop_args = ["-c", str(crop_height), str(width), "--cropOffset", str(top), "0"]

    cropped = tempdir / "cropped.png"
    bmp = tempdir / "panel.bmp"
    subprocess.check_call(["sips", *crop_args, str(source), "--out", str(cropped)], stdout=subprocess.DEVNULL)
    subprocess.check_call(["sips", "-z", str(HEIGHT), str(WIDTH), "-s", "format", "bmp",
                           str(cropped), "--out", str(bmp)], stdout=subprocess.DEVNULL)
    return bmp


def bmp_rgb565(path):
    data = path.read_bytes()
    if data[:2] != b"BM":
        raise ValueError("not a BMP: " + str(path))
    offset = struct.unpack_from("<I", data, 10)[0]
    width, signed_height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    compression = struct.unpack_from("<I", data, 30)[0]
    if (width, abs(signed_height), bpp, compression) != (WIDTH, HEIGHT, 24, 0):
        raise ValueError("unexpected BMP encoding: %sx%s, %s bpp, compression %s" %
                         (width, signed_height, bpp, compression))
    height = abs(signed_height)
    stride = ((width * 3 + 3) // 4) * 4
    output = bytearray(width * height * 2)
    pos = 0
    for y in range(height):
        src_y = y if signed_height < 0 else height - 1 - y
        row = offset + src_y * stride
        for x in range(width):
            b, g, r = data[row + x * 3:row + x * 3 + 3]
            d = (BAYER4[y & 3][x & 3] - 7.5) / 16.0
            r = max(0, min(255, int(r + d * 8.0 + 0.5)))
            g = max(0, min(255, int(g + d * 4.0 + 0.5)))
            b = max(0, min(255, int(b + d * 8.0 + 0.5)))
            pixel = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            output[pos] = pixel & 0xFF
            output[pos + 1] = pixel >> 8
            pos += 2
    return output


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("source_dir", type=pathlib.Path)
    parser.add_argument("output_dir", type=pathlib.Path)
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vc-slides-") as tmp:
        tempdir = pathlib.Path(tmp)
        for index, filename in enumerate(SLIDES):
            source = args.source_dir / filename
            if not source.is_file():
                raise FileNotFoundError(source)
            bmp = crop_and_bmp(source, tempdir)
            out = args.output_dir / ("%02d.rgb565" % index)
            out.write_bytes(bmp_rgb565(bmp))
            print("%s: %d bytes" % (out, out.stat().st_size))


if __name__ == "__main__":
    main()
