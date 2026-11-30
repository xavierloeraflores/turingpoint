"""Build the drone's shared 4K PBR atlas. Run with Python, NumPy and Pillow."""

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

# sRGB finish, roughness, metallic, emissive mask, amount of oxidation.
FINISHES = [
    ((181, 177, 159), 0.54, 0.24, 0, 0.38),  # ceramic-white painted armour
    ((62, 65, 62), 0.57, 0.78, 0, 0.32),  # powder-coated frame
    ((123, 125, 117), 0.32, 0.92, 0, 0.12),  # machined edge
    ((97, 67, 48), 0.60, 0.72, 0, 0.52),  # oxidised iron
    ((32, 33, 32), 0.76, 0.06, 0, 0.00),  # rubber
    ((116, 38, 24), 0.49, 0.18, 0, 0.08),  # insulated red wire
    ((196, 138, 62), 0.55, 0.22, 0, 0.22),  # safety ochre
    ((48, 51, 49), 0.39, 0.54, 0, 0.08),  # composite blade
    ((50, 12, 9), 0.20, 0.64, 0.01, 0.00),  # smoked optical glass
    ((255, 61, 16), 0.18, 0.18, 0.90, 0.00),  # lamp
    ((179, 25, 12), 0.23, 0.46, 0.26, 0.00),  # coated lens
    ((146, 89, 54), 0.36, 0.78, 0, 0.17),  # windings
    ((33, 35, 31), 0.67, 0.08, 0, 0.04),  # stencil ink
    ((100, 106, 99), 0.54, 0.65, 0, 0.32),  # field-grey panels
    ((192, 69, 32), 0.51, 0.22, 0, 0.26),  # oxide-red paint
    ((205, 201, 176), 0.60, 0.20, 0, 0.14),  # service labels
]


def build(directory):
    directory.mkdir(parents=True, exist_ok=True)
    size = 1024
    atlases = {key: Image.new("RGB", (size * 4, size * 4)) for key in ("Base", "RME", "Normal")}
    for i, (color, rough, metal, emission, wear) in enumerate(FINISHES):
        rng = np.random.default_rng(941 + i)

        def noise(cells, generator=rng):
            grid = generator.integers(0, 256, (cells, cells), dtype=np.uint8)
            return (
                np.asarray(
                    Image.fromarray(grid).resize((size, size), Image.Resampling.BICUBIC), dtype=np.float32
                )
                / 255
                - 0.5
            )

        grain = noise(size)
        coarse = noise(8) * 0.68 + noise(31) * 0.48
        pits = coarse + noise(96) * 0.37 + noise(310) * 0.25 + grain * 0.12
        chip = np.clip((pits - (0.58 - wear * 0.92)) * 28, 0, 1) if wear else np.zeros_like(grain)
        exposed = np.clip((pits - (0.63 - wear * 0.92)) * 21, 0, 1) * chip
        scratches = Image.new("L", (size, size))
        pen = ImageDraw.Draw(scratches)
        for _ in range(int(1250 * wear)):
            x, y = rng.integers(0, size, 2)
            dx, dy = rng.normal(0, (21, 9))
            pen.line((x, y, x + dx, y + dy), fill=int(rng.integers(48, 210)), width=1)
        scuff = np.asarray(scratches, dtype=np.float32) / 255
        patina = (coarse * 19 + grain * 13) * (0.25 if emission or i == 8 else 1)
        base = np.array(color) + patina[:, :, None]
        iron = np.array([73, 57, 46]) + (coarse * 60 + grain * 38)[:, :, None]
        oxide = np.array([120, 66, 37]) + (noise(70) * 52 + grain * 43)[:, :, None]
        rgb = base * (1 - chip[:, :, None]) + iron * chip[:, :, None]
        rgb = rgb * (1 - exposed[:, :, None]) + oxide * exposed[:, :, None]
        rgb += scuff[:, :, None] * 70
        finish = (
            np.stack(
                (
                    rough + coarse * 0.13 + chip * 0.22 - scuff * 0.24,
                    metal * (1 - exposed * 0.8) + scuff * 0.18,
                    np.full_like(grain, emission),
                ),
                axis=-1,
            )
            * 255
        )
        if i == 10:
            # A coated glass optic over a warm filament; the dome has dedicated radial UVs.
            y, x = np.mgrid[-1 : 1 : complex(size), -1 : 1 : complex(size)]
            r = np.hypot(x, y)
            hot = np.exp(-19 * r * r)
            arc = np.exp(-(((r - 0.74) / 0.044) ** 2)) * (0.46 + 0.38 * np.sin(np.arctan2(y, x) * 3))
            glint = np.exp(-(((x + 0.32) / 0.18) ** 2 + ((y + 0.38) / 0.065) ** 2))
            rgb = np.stack(
                (
                    30 + 182 * hot + 82 * arc + 78 * glint,
                    8 + 76 * hot**2 + 31 * arc + 65 * glint,
                    8 + 23 * hot**3 + 20 * arc + 61 * glint,
                ),
                axis=-1,
            )
            filament = np.exp(-((x / 0.11) ** 2 + (y / 0.16) ** 2))
            rgb += filament[:, :, None] * np.array([52, 87, 49])
            finish[:, :, 0] = 35 + 15 * r
            finish[:, :, 1] = 137
            finish[:, :, 2] = np.clip(155 * hot + 90 * filament + 40 * arc, 0, 255)
        if i == 15:
            # Printed identification plate. Text and barcode sit beneath the same chipped finish.
            plate = Image.new("RGB", (size, size), (46, 48, 45))
            draw = ImageDraw.Draw(plate)

            ivory = (208, 202, 179)
            draw.rectangle((40, 62, 984, 962), outline=(145, 141, 123), width=9)
            draw.rectangle((65, 85, 960, 213), fill=(162, 114, 61))
            draw.text((86, 92), "AIRBORNE SYSTEMS", font=ImageFont.load_default(size=88), fill=(35, 34, 28))
            draw.text((65, 240), "XR-04", font=ImageFont.load_default(size=262), fill=ivory)
            draw.line((68, 565, 957, 565), fill=ivory, width=10)
            draw.text((69, 596), "INSPECTION   /   0718", font=ImageFont.load_default(size=66), fill=ivory)
            for b in range(68, 950, 13):
                draw.rectangle((b, 738, b + int(rng.integers(2, 9)), 868), fill=ivory)
            rgb = np.asarray(plate, dtype=np.float32) + (grain * 17)[:, :, None]
            rgb *= 1 - chip[:, :, None] * 0.45
        height = chip * -1.4 - exposed * 0.5 - scuff * 0.45 + grain * (0.14 if wear else 0.025)
        dy, dx = np.gradient(height)
        normals = np.stack((-dx, -dy, np.ones_like(dx)), axis=-1)
        normals /= np.linalg.norm(normals, axis=-1, keepdims=True)
        origin = ((i % 4) * size, (i // 4) * size)
        for key, data in (("Base", rgb), ("RME", finish), ("Normal", (normals * 0.5 + 0.5) * 255)):
            atlases[key].paste(Image.fromarray(np.uint8(np.clip(data, 0, 255))), origin)
    for key, atlas in atlases.items():
        atlas.save(directory / f"T_Drone_{key}.png", compress_level=3)


if __name__ == "__main__":
    build(Path(sys.argv[1]))
