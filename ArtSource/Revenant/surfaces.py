"""Bake the shared enemy atlas from the supplied reference. Run with Python, Pillow and NumPy."""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def bake(reference, output):
    rng = np.random.default_rng(2050)
    size = 1024
    res = (size, size)
    y, x = np.mgrid[:size, :size]
    photo = Image.open(reference).convert("RGB")

    def noise(grid):
        small = Image.fromarray(rng.integers(0, 256, (grid, grid), dtype=np.uint8))
        return np.asarray(small.resize(res, Image.Resampling.BICUBIC), dtype=float) / 255

    def sample(box):
        patch = photo.crop(box).resize(res, Image.Resampling.LANCZOS)
        rgb = np.asarray(patch, dtype=float)
        low = np.asarray(patch.filter(ImageFilter.GaussianBlur(50)), dtype=float)
        return np.clip(rgb / np.maximum(low, 18), .27, 2.2)

    # Sample unoccluded plate and textile surfaces at normalized reference coordinates.
    def box(values):
        return tuple(int(v * photo.size[i % 2]) for i, v in enumerate(values))

    plate = sample(box((.603, .044, .691, .161)))
    weave = sample(box((.257, .195, .309, .249)))
    coarse, speckle, pits = noise(11), noise(68), noise(400)
    grain = rng.normal(0, .046, res)
    wear = .36 * coarse + .30 * speckle + .22 * pits + .12 * noise(4) + grain
    scratch_img = Image.new("L", res)
    pen = ImageDraw.Draw(scratch_img)
    for _ in range(900):
        u, v = rng.integers(size, size=2)
        length = rng.exponential(13) + 2
        pen.line((u, v, u + length, v - length * rng.uniform(.3, 1.7)),
                 fill=int(rng.integers(30, 160)), width=1)
    scratches = np.asarray(scratch_img, dtype=float) / 255
    rust = np.clip((wear - .53) * 12, 0, 1)
    bare = np.clip((wear - .48) * 22, 0, 1)
    rust_color = np.stack((78 + pits*82, 40 + pits*45, 21 + pits*31), -1)
    armor = plate ** .68 * [171, 162, 143] * (.87 + .23*pits[..., None])
    armor = armor*(1-bare[..., None]) + (plate**.4*[76, 71, 60])*bare[..., None]
    armor = armor*(1-rust[..., None]) + rust_color*rust[..., None] + scratches[..., None]*56
    steel = (19 + 26*wear + 14*pits + scratches*110)[..., None]*[.89, .96, 1.]
    iron = (70 + 35*wear + 26*np.sin(x*.88)*.19 + 28*pits + scratches*90)[..., None]*[1., .96, .84]
    fabric_ribs = np.sin((x + 1.6*np.sin(y*.12))*.88) * np.cos(y*.77)
    cloth = weave**.44 * [68, 58, 44] * (1+.13*fabric_ribs+.20*(speckle-.5))[..., None]
    tiles = [(armor, 1-bare*.22-rust*.07, .58+.30*rust+.14*pits, bare*(1-rust)*.85,
              (1-bare)*.60 + plate.mean(-1)*.30 + pits*.26 - scratches),
             (steel, .93+.07*pits, .32+.33*wear, .78+.19*pits, pits*.16-scratches),
             (iron, .92+.08*pits, .29+.25*wear, .86+.10*pits, grain*.43-scratches),
             (cloth, .82+.13*pits, .85+.13*pits, pits*0, fabric_ribs*.33+weave.mean(-1)*.29)]
    maps = {name: Image.new("RGB", (size*2, size*2)) for name in ("Base", "Normal", "ORM")}
    for i, (base, ao, rough, metal, height) in enumerate(tiles):
        dy, dx = np.gradient(height)
        normal = np.stack((-dx*2.1, dy*2.1, np.ones(res)), -1)
        normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
        images = [base, (normal*.5+.5)*255, np.stack((ao, rough, metal), -1)*255]
        for atlas, data in zip(maps.values(), images):
            atlas.paste(Image.fromarray(np.clip(data, 0, 255).astype(np.uint8)), ((i%2)*size,(i//2)*size))
    output.mkdir(parents=True, exist_ok=True)
    for suffix, atlas in maps.items():
        atlas.save(output / f"T_Revenant_{suffix}.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("reference", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    bake(args.reference, args.output)
