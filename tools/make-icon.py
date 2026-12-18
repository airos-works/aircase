#!/usr/bin/env python3
"""Generate airCase's 64-unit HVIF icon and optional PNG previews.

Run: python3 tools/make-icon.py [--no-preview]
Outputs go to this checkout's resources directory, independent of cwd.
Only previews require Pillow. All lettering is drawn as vector paths.
"""
from pathlib import Path
import argparse
import sys

# Keep regeneration from leaving bytecode outside the artwork outputs.
sys.dont_write_bytecode = True
import hvif

C = hvif.hex_color
K = 0.55228475


class Icon:
    def __init__(self):
        self.styles, self.paths, self.shapes = [], [], []

    def solid(self, color, alpha=255):
        self.styles.append({'color': C(color, alpha)})
        return len(self.styles) - 1

    def linear(self, start, end, colors):
        self.styles.append(hvif.linear_gradient(start, end, [
            (i / (len(colors) - 1), C(c)) for i, c in enumerate(colors)]))
        return len(self.styles) - 1

    def radial(self, center, radius, stops, ratio=1):
        self.styles.append(hvif.radial_gradient(center, radius, [
            (offset, C(color, alpha)) for offset, color, alpha in stops], ratio))
        return len(self.styles) - 1

    def shape(self, style, points, detail=False, face=False):
        if face:
            # One affine plane for the paper, header, rings and numerals.
            points = [tuple((x + 7, y + 7 + x * .20)
                            for x, y in hvif.normalize_point(p)) for p in points]
        self.paths.append({'closed': True, 'points': points})
        shape = {'style': style, 'paths': [len(self.paths) - 1]}
        if detail:
            # Encodes exactly as LOD byte 32: absent at 16/32, present at 64+.
            shape['lod'] = (32 / 63.75, 4.0)
        self.shapes.append(shape)

    def ellipse(self, style, cx, cy, rx, ry, **kw):
        self.shape(style, [
            ((cx + rx, cy), (cx + rx, cy - K * ry), (cx + rx, cy + K * ry)),
            ((cx, cy + ry), (cx + K * rx, cy + ry), (cx - K * rx, cy + ry)),
            ((cx - rx, cy), (cx - rx, cy + K * ry), (cx - rx, cy - K * ry)),
            ((cx, cy - ry), (cx - K * rx, cy - ry), (cx + K * rx, cy - ry)),
        ], **kw)

    def rounded(self, style, left, top, right, bottom, r, **kw):
        k = r * (1 - K)
        self.shape(style, [
            ((left + r, top), (left + k, top), (left + r, top)),
            ((right - r, top), (right - r, top), (right - k, top)),
            ((right, top + r), (right, top + k), (right, top + r)),
            ((right, bottom - r), (right, bottom - r), (right, bottom - k)),
            ((right - r, bottom), (right - k, bottom), (right - r, bottom)),
            ((left + r, bottom), (left + r, bottom), (left + k, bottom)),
            ((left, bottom - r), (left, bottom - k), (left, bottom - r)),
            ((left, top + r), (left, top + r), (left, top + k)),
        ], **kw)

    def data(self):
        return dict(styles=self.styles, paths=self.paths, shapes=self.shapes)


def app_icon():
    icon = Icon()
    # A leather record case, open: a record and a CD stand in it.
    back = icon.linear((10, 18), (54, 40), ['5a2f1a', '3a1c0e'])
    icon.rounded(back, 8, 22, 56, 44, 4)
    # The record, half out.
    vinyl = icon.radial((28, 22), 18, [(0, '3a3a3e', 255), (0.55, '111114', 255),
                                       (1, '000000', 255)])
    icon.ellipse(vinyl, 28, 25, 18, 18)
    groove = icon.solid('ffffff', 34)
    icon.ellipse(groove, 22, 17, 5, 2.4, detail=True)
    label = icon.linear((24, 21), (32, 29), ['f2685a', 'b8322a'])
    icon.ellipse(label, 28, 25, 6, 6)
    icon.ellipse(icon.solid('1a0c06'), 28, 25, 1.2, 1.2)
    # A CD behind on the right.
    disc = icon.linear((38, 14), (58, 34), ['f4f7fb', 'a9c9e9', 'f3c4ee', 'c7d0d8'])
    icon.ellipse(disc, 47, 27, 10, 10)
    icon.ellipse(icon.solid('6a7884'), 47, 27, 2.6, 2.6)
    # The front of the case.
    front = icon.linear((6, 34), (12, 62), ['b06a3a', '7a3f1c', '532810'])
    icon.rounded(front, 5, 34, 59, 60, 5)
    lip = icon.linear((6, 34), (6, 39), ['e0a070', 'a0582a'])
    icon.rounded(lip, 5, 34, 59, 38.5, 2)
    stitch = icon.solid('f0cf9a', 170)
    for x in range(9, 56, 4):
        icon.rounded(stitch, x, 41, x + 2.2, 41.9, 0.4, detail=True)
        icon.rounded(stitch, x, 55.4, x + 2.2, 56.3, 0.4, detail=True)
    brass = icon.linear((22, 44), (42, 52), ['fff0b0', 'd6a540', '8e6418'])
    icon.rounded(brass, 22, 44, 42, 52.5, 1.6)
    icon.rounded(icon.solid('6e4a10', 200), 25, 47.4, 39, 48.8, 0.6, detail=True)
    return icon.data()


def render(icon, size):
    # hvif.preview currently ignores shape LOD; match Haiku's scale filtering
    # here without modifying the shared reader/renderer.
    scale = size / 64
    visible = dict(icon, shapes=[s for s in icon['shapes']
                   if s.get('lod', (0, 4))[0] <= scale <= s.get('lod', (0, 4))[1]])
    return hvif.preview(visible, size)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--no-preview', action='store_true', help='write HVIF without Pillow')
    args = parser.parse_args()
    out = Path(__file__).resolve().parent.parent / 'resources'
    out.mkdir(exist_ok=True)
    # Quantization can turn fractional coordinates into compact integers.
    # A second encoding canonicalizes those paths before verifying stability.
    encoded = hvif.encode(hvif.decode(hvif.encode(app_icon())))
    if len(encoded) >= 6000:
        raise ValueError('icon exceeds the 6 KB budget')
    decoded = hvif.decode(encoded)
    if hvif.encode(decoded) != encoded:
        raise ValueError('HVIF round-trip changed the icon')
    target = out / 'airCase.hvif'
    target.write_bytes(encoded)
    outputs = [target]
    if not args.no_preview:
        for size in (256, 32, 16):
            suffix = '' if size == 256 else f'-{size}'
            target = out / f'airCase{suffix}-preview.png'
            render(decoded, size).save(target)
            outputs.append(target)
    for target in outputs:
        print(f'{target.relative_to(out.parent)}: {target.stat().st_size:,} bytes')


if __name__ == '__main__':
    main()
