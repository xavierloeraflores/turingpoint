"""Synthesize the weather beds and distant thunder at import time, using only the standard library."""
from array import array
from math import cos, exp, pi, sin, tau
from pathlib import Path
from random import Random
import wave

import unreal as ue


def build_audio(folder):
    rate = 22050
    exchange = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "ArtExchange/Weather"
    exchange.mkdir(parents=True, exist_ok=True)
    tools = ue.AssetToolsHelpers.get_asset_tools()
    assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
    for kind in ("Wind", "Rain", "Thunder"):
        rng = Random(1847)
        samples = array("h")
        low = mid = last = drop = phase = resonance = 0.
        duration = 6 if kind == "Thunder" else 10
        for i in range(rate * duration):
            t = i / rate
            white = rng.uniform(-1., 1.)
            low += .018 * (white - low)
            mid += .19 * (white - mid)
            if kind == "Thunder":
                swell = (1 - exp(-t * 3)) * exp(-t * .84)
                echo = exp(-abs(t - 1.7) * 1.8) + .7 * exp(-abs(t - 3.2) * 2.1)
                value = (low * 3.5 + .18 * sin(tau * (42*t - 1.8*t*t))) * (swell + .45*echo)
                value += .22 * (mid - low) * exp(-abs(t - .35) * 8)
                value *= min(1., t * 18, (duration - t) * 3)
            elif kind == "Rain":
                if rng.random() < .0018:
                    drop = rng.uniform(.09, .3)
                    resonance = rng.uniform(.34, .99)
                    phase = 0
                phase += resonance
                drop *= .984
                value = .29 * mid + .095 * (white - last) + drop * sin(phase)
            else:
                gust = .49 + .22 * sin(tau*t/duration) + .18 * cos(3*tau*t/duration)
                value = (3.1*low + .29*mid) * gust
            last = white
            samples.append(round(32767 * max(-1., min(1., value))))
        if kind != "Thunder":
            # Overlap the tail and head so the bed stays continuous across loop boundaries.
            overlap = rate // 4
            for i in range(overlap):
                blend = .5 - .5 * cos(pi * i / overlap)
                samples[i] = round(samples[-overlap+i]*(1-blend) + samples[i]*blend)
            del samples[-overlap:]
        path = exchange / ("A_Weather" + kind + ".wav")
        with wave.open(str(path), "wb") as wav:
            wav.setparams((1, 2, rate, 0, "NONE", ""))
            wav.writeframes(samples.tobytes())
        task = ue.AssetImportTask()
        task.filename, task.destination_path = str(path), folder
        task.automated, task.replace_existing, task.save = True, True, True
        tools.import_asset_tasks([task])
        sound = assets.load_asset(folder + "/" + path.stem)
        assert sound
        sound.set_editor_property("looping", kind != "Thunder")
        assert assets.save_loaded_asset(sound, False)
