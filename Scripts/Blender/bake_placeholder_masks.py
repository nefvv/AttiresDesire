"""Bakes region masks for the M0/M1 placeholder items and the base body's eyes (spec §5, art style guide §2; FR-025, FR-026).

Run headless (Blender 5.3, no add-ons needed) on the placeholder blend, after build_placeholder_items.py:
    blender.exe --background ArtSource/Placeholders/placeholders.blend --python Scripts/Blender/bake_placeholder_masks.py -- --out ArtSource/Placeholders

Placeholders only (CLAUDE.md §11): the masks follow the real convention (RGB = color region 0/1/2, linear, black = no region so the
material's own Color shows) and are painted from simple geometric rules per face, rasterized into the item's UV layout:
    hair_short_01 / hair_ponytail_01   R = hair color, G = highlight band (the "angel ring", 55-72 % of the hair's height)
    top_tank_01                        R = main, G = trim (hem below 12 % and the top edge above 90 % of the height)
    body eyes                          R = left iris, G = right iris: eye faces whose normal points within 40 degrees of the
                                       looking direction (-Y); the rest of the eyeball (sclera) stays black = the material's Color
Output (overwritten, idempotent): <out>/<item_id>/T_<Name>_M.png (512 x 512) and <out>/body_a_masks/T_BodyA_Eyes_M.png (256 x 256).
"""

import argparse
import math
import os
import sys

import bpy
import numpy as np

ITEMS = {
    # object, item folder, texture name, size, rule
    "SK_Hair_Short01": ("hair_short_01", "T_Hair_Short01_M", 512, "hair"),
    "SK_Hair_Ponytail01": ("hair_ponytail_01", "T_Hair_Ponytail01_M", 512, "hair"),
    "SK_Top_Tank01": ("top_tank_01", "T_Top_Tank01_M", 512, "top"),
}
BODY = "SK_BodyA"
EYES_MATERIAL_INDEX = 2
IRIS_HALF_ANGLE_DEG = 40.0
PAD_PIXELS = 4


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True)
    return parser.parse_args(argv)


def face_data(obj):
    """Per polygon: center, normal, loop uv list (object space, basis shape)."""
    mesh = obj.data
    uv = mesh.uv_layers.active.data
    faces = []
    for poly in mesh.polygons:
        coords = [tuple(uv[i].uv) for i in poly.loop_indices]
        faces.append((poly.center.copy(), poly.normal.copy(), coords, poly.material_index))
    return faces


def rasterize(faces, channels, size):
    """faces: [(uv coords)], channels: [(r, g, b)] per face. Returns float32 (size, size, 3), padded."""
    img = np.zeros((size, size, 3), dtype=np.float32)
    covered = np.zeros((size, size), dtype=bool)
    for coords, rgb in zip(faces, channels):
        if rgb is None:
            continue
        pts = np.array(coords, dtype=np.float64) * size
        for k in range(1, len(pts) - 1):
            a, b, c = pts[0], pts[k], pts[k + 1]
            x0, x1 = int(max(0, math.floor(min(a[0], b[0], c[0]) - 0.5))), int(min(size - 1, math.ceil(max(a[0], b[0], c[0]) + 0.5)))
            y0, y1 = int(max(0, math.floor(min(a[1], b[1], c[1]) - 0.5))), int(min(size - 1, math.ceil(max(a[1], b[1], c[1]) + 0.5)))
            if x1 < x0 or y1 < y0:
                continue
            xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(d) < 1e-12:
                continue
            w0 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / d
            w1 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / d
            w2 = 1.0 - w0 - w1
            eps = -0.02  # conservative: a pixel whose center is just outside still counts
            inside = (w0 >= eps) & (w1 >= eps) & (w2 >= eps)
            region = (slice(y0, y1 + 1), slice(x0, x1 + 1))
            img[region][inside] = rgb
            covered[region] |= inside
    # Pad the islands so filtering and mips don't bleed black into them.
    for _ in range(PAD_PIXELS):
        grown = img.copy()
        grown_cov = covered.copy()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                src = np.roll(np.roll(img, dy, axis=0), dx, axis=1)
                src_cov = np.roll(np.roll(covered, dy, axis=0), dx, axis=1)
                take = src_cov & ~grown_cov
                grown[take] = src[take]
                grown_cov |= take
        img, covered = grown, grown_cov
    return img, covered


def save_png(img, path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    rgba = np.ones((size, size, 4), dtype=np.float32)
    rgba[:, :, :3] = img
    image = bpy.data.images.new("mask_tmp", size, size, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels = rgba.flatten().tolist()
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)


def height_fraction(faces):
    zs = [f[0].z for f in faces]
    lo, hi = min(zs), max(zs)
    return [(z - lo) / (hi - lo) if hi > lo else 0.5 for z in zs]


def item_channels(rule, faces):
    t = height_fraction(faces)
    out = []
    for frac in t:
        if rule == "hair":
            out.append((0.0, 1.0, 0.0) if 0.55 <= frac <= 0.72 else (1.0, 0.0, 0.0))
        else:
            out.append((0.0, 1.0, 0.0) if frac < 0.12 or frac > 0.90 else (1.0, 0.0, 0.0))
    return out


def main():
    args = parse_args()
    out = os.path.abspath(args.out)
    for obj_name, (folder, tex, size, rule) in ITEMS.items():
        obj = bpy.data.objects[obj_name]
        faces = face_data(obj)
        img, covered = rasterize([f[2] for f in faces], item_channels(rule, faces), size)
        save_png(img, os.path.join(out, folder, tex + ".png"), size)
        print(f"[bake_placeholder_masks] {tex}: {len(faces)} faces, {covered.mean() * 100:.0f} % of the texture covered, R {np.mean(img[:, :, 0] > 0.5) * 100:.0f} % G {np.mean(img[:, :, 1] > 0.5) * 100:.0f} %")

    body = bpy.data.objects[BODY]
    faces = [f for f in face_data(body) if f[3] == EYES_MATERIAL_INDEX]
    cos_limit = math.cos(math.radians(IRIS_HALF_ANGLE_DEG))
    channels = []
    left = right = 0
    for center, normal, _, _ in faces:
        # The body faces -Y with Z up: the character's left is +X.
        iris = -normal.y > cos_limit * normal.length
        if not iris:
            channels.append((0.0, 0.0, 0.0))
        elif center.x > 0:
            channels.append((1.0, 0.0, 0.0))
            left += 1
        else:
            channels.append((0.0, 1.0, 0.0))
            right += 1
    img, covered = rasterize([f[2] for f in faces], channels, 256)
    save_png(img, os.path.join(out, "body_a_masks", "T_BodyA_Eyes_M.png"), 256)
    print(f"[bake_placeholder_masks] T_BodyA_Eyes_M: {len(faces)} eye faces, iris faces left {left} right {right}")


main()
