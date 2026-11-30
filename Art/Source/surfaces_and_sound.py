"""Bake tileable PBR detail and synthesize the two original Arc Lance cues."""
from pathlib import Path
import runpy
import wave

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "Surfaces"
OUT.mkdir(exist_ok=True)
rng = np.random.default_rng(2050)
N = 1024


def noise(n):
    # Wrap a low resolution field before resizing, then take the centre tile.
    field = rng.integers(0, 256, (n, n), dtype=np.uint8)
    tiled = Image.fromarray(np.tile(field, (3, 3)))
    enlarged = tiled.resize((3 * N, 3 * N), Image.Resampling.BICUBIC)
    return np.asarray(enlarged.crop((N, N, N * 2, N * 2))).astype(float) / 255


def write(name, channels):
    Image.fromarray(np.uint8(np.clip(channels, 0, 1) * 255)).save(OUT / (name + ".png"))


for name, metal, rough in [("Aggregate", 0, .78), ("Enamel", .28, .44), ("Alloy", .88, .34)]:
    cloud = .49 * noise(6) + .30 * noise(22) + .21 * noise(76)
    grit = rng.random((N, N))
    chips = np.maximum(0, noise(150) - .66) * (cloud > .46)
    if name == "Alloy":
        grain = np.tile(rng.random((N, 1)), (1, N))
        height = .32 * grain + .18 * grit + .16 * cloud
    elif name == "Aggregate":
        height = .25 * cloud + .44 * noise(200) + .24 * grit - chips
    else:
        height = .10 * grit + .13 * cloud - chips * .6
    tone = .70 + .26 * cloud + .09 * grit - chips * .8
    write(name + "_Base", np.stack((tone, tone - .009, tone - .022), axis=-1))
    dx = np.roll(height, 1, 1) - np.roll(height, -1, 1)
    dy = np.roll(height, 1, 0) - np.roll(height, -1, 0)
    normal = np.stack((dx, dy, np.ones_like(dx)), axis=-1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    write(name + "_Normal", normal * .5 + .5)
    write(name + "_ORM", np.stack((1 - chips * .6, rough + .22 * (cloud - .45) + chips,
                                   np.full_like(cloud, metal) + chips * .1), axis=-1))

audio = ROOT / "ArcLance"
audio.mkdir(exist_ok=True)
rate = 48000
for charging, name in [(True, "SW_ArcCharge"), (False, "SW_ArcDischarge")]:
    t = np.arange(int(rate * (.86 if charging else .72))) / rate
    noise_signal = rng.normal(0, 1, len(t))
    if charging:
        phase = 2 * np.pi * (100 * t + 420 * t ** 2)
        samples = (np.sin(phase) + .25 * np.sin(3 * phase)) * np.sin(np.pi * t / .86) ** 2
        samples += .13 * noise_signal * np.exp(-14 * t)
    else:
        snap = noise_signal - np.roll(noise_signal, 1)
        samples = .75 * np.sin(2 * np.pi * (53 * t + 6 * (1 - np.exp(-23 * t)))) * np.exp(-9 * t)
        samples += .60 * snap * np.exp(-70 * t)
        samples += .27 * np.sin(2 * np.pi * (522 * t + 1.5 * np.sin(35 * t))) * np.exp(-10 * t)
    samples[:48] *= np.linspace(0, 1, 48)
    samples[-480:] *= np.linspace(1, 0, 480)
    with wave.open(str(audio / (name + ".wav")), "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        out.writeframes(np.int16(samples * (27000 / np.max(abs(samples)))).tobytes())

runpy.run_path(str(ROOT/"ContinuityVault/surfaces.py"),run_name="__main__")
