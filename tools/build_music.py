"""Fills assets/music/: tracks copied from the CC0 pack, and two loops made here.

    python tools/build_music.py

A file is <layer>_<n>.<ext>; src/audio/music_mix.hpp says when each layer is
heard. To try another track, change a line here - or drop a .ogg, .mp3 or .wav
of the right name into assets/music/ - and configure.

The tracks are all CC0 (public domain), from opengameart.org.
"""
import shutil
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
PACK = ROOT.parent / "Asset packs" / "Music (CC0)"
OUT = ROOT / "assets" / "music"

TRACKS = {
    "surface_1": "forget_me_not_in_f_major.ogg",       # Forget Me Not, Kistol
    "surface_2": "bluebonnet_in_b_major_1.ogg",        # Bluebonnet, Kistol
    "surface_3": "harmony_in_the_mists.ogg",           # Tsorthan Grove
    "surface_4": "013_Another_August.mp3",             # cynicmusic
    "surface_5": "003_Vaporware_1.mp3",                # cynicmusic
    "bones_1": "Insistent.ogg",                        # yd
    "radiation_1": "ruskerdax_-_menacing_otherworld.mp3",  # Ruskerdax
    "dark_1": "cybersecutor.mp3",                      # ShggothSlave
}

RATE, SECONDS = 22050, 12
N = RATE * SECONDS
T = np.arange(N) / RATE
rng = np.random.default_rng(1)

# Both loops join without a click because everything in them repeats exactly
# once a loop: tones have a whole number of cycles in it, and noise is made as
# a spectrum, whose inverse transform is periodic.


def noise(low, high):
    """Noise between two frequencies, peaking near 1."""
    freq = np.fft.rfftfreq(N, 1 / RATE)
    spectrum = np.exp(2j * np.pi * rng.random(len(freq))) * ((freq > low) & (freq < high))
    out = np.fft.irfft(spectrum, N)
    return out / np.abs(out).max()


def buzz():
    """A tired fluorescent tube: mains hum, its overtones, a thread of hiss."""
    out = np.zeros(N)
    for overtone, level in enumerate((1.0, 0.55, 0.40, 0.22, 0.16, 0.10, 0.07), 1):
        out += level * np.sin(2 * np.pi * 120 * overtone * T + overtone)
    sway = 1 + 0.18 * noise(0.1, 0.8) + 0.10 * noise(3, 9)
    return out * sway + 0.5 * noise(3000, 9000)


def static():
    """The same tube failing: arcs that catch and drop, over radio hiss."""
    catching = np.clip(noise(1.0, 14.0) * 3.0, 0, 1)
    arc = np.sign(np.sin(2 * np.pi * 120 * T)) * np.abs(noise(800, 7000)) ** 0.5
    crackle = np.zeros(N)
    for at in rng.integers(0, N, 260):
        tail = np.exp(-np.arange(400) / rng.uniform(15, 90))
        crackle[(at + np.arange(400)) % N] += rng.uniform(0.3, 1.0) * tail * rng.standard_normal(400)
    return 0.8 * arc * catching + 0.7 * crackle + 0.35 * noise(1500, 8000)


def save(name, samples):
    samples = samples / np.abs(samples).max() * 0.8
    with wave.open(str(OUT / f"{name}.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((samples * 32767).astype("<i2").tobytes())
    print(f"{name}: rms {np.sqrt((samples ** 2).mean()):.3f}, "
          f"join {abs(samples[0] - samples[-1]):.3f}")


def main():
    missing = [f for f in TRACKS.values() if not (PACK / f).exists()]
    if missing:
        sys.exit(f"not in {PACK}: {' '.join(missing)}")
    OUT.mkdir(parents=True, exist_ok=True)
    for name, source in TRACKS.items():
        shutil.copyfile(PACK / source, OUT / (name + Path(source).suffix))
    save("buzz_1", buzz())
    save("static_1", static())


if __name__ == "__main__":
    main()
