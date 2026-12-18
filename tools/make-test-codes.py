#!/usr/bin/env python3
# Draws EAN-13 barcodes on a dark "back cover", slightly turned, for the
# scanner's test camera (AIRCASE_TEST_CAMERA, see docs/TESTING.md).
#
#     tools/make-test-codes.py OUTDIR [code=name ...]
#
# Without codes it draws dsotm.png (The Dark Side of the Moon, CD) and
# 1984.png (Nineteen Eighty-Four, Penguin paperback). Needs Pillow.
import sys
from pathlib import Path
from PIL import Image, ImageDraw

L = ["0001101", "0011001", "0010011", "0111101", "0100011", "0110001",
     "0101111", "0111011", "0110111", "0001011"]
G = ["0100111", "0110011", "0011011", "0100001", "0011101", "0111001",
     "0000101", "0010001", "0001001", "0010111"]
R = ["1110010", "1100110", "1101100", "1000010", "1011100", "1001110",
     "1010000", "1000100", "1001000", "1110100"]
PARITY = ["LLLLLL", "LLGLGG", "LLGGLG", "LLGGGL", "LGLLGG", "LGGLLG",
          "LGGGLL", "LGLGLG", "LGLGGL", "LGGLGL"]


def ean13(code):
    if len(code) == 12:	# UPC-A
        code = "0" + code
    digits = [int(c) for c in code]
    bits = "101"
    for i in range(6):
        table = L if PARITY[digits[0]][i] == "L" else G
        bits += table[digits[1 + i]]
    bits += "01010"
    for i in range(6):
        bits += R[digits[7 + i]]
    return code, bits + "101"


def render(code, path):
    code, bits = ean13(code)
    module, width, height = 5, 1400, 900
    image = Image.new("RGB", (width, height), (205, 195, 180))
    draw = ImageDraw.Draw(image)
    draw.rectangle((60, 60, width - 60, height - 60), fill=(30, 30, 40))
    left = (width - len(bits) * module) // 2
    top = 300
    draw.rectangle((left - 60, top - 40, left + len(bits) * module + 60, top + 320),
        fill=(255, 255, 255))
    for i, bit in enumerate(bits):
        if bit == "1":
            draw.rectangle((left + i * module, top, left + i * module + module - 1,
                top + 250), fill=(0, 0, 0))
    draw.text((left, top + 262), code, fill=(0, 0, 0))
    image.rotate(4, fillcolor=(205, 195, 180)).save(path)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__ or "usage: make-test-codes.py OUTDIR [code=name ...]")
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    pairs = sys.argv[2:] or ["724382975229=dsotm", "9780141036144=1984"]
    for pair in pairs:
        code, name = pair.split("=", 1)
        render(code, out / (name + ".png"))
        print(out / (name + ".png"))


main()
