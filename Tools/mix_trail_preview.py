"""Render a 20-second stereo audition from the original trail bank.

This is an offline arrangement, not a recording of a play session. Requires
numpy and scipy. The result lives under ArtDirection, outside packaged content.
"""
from pathlib import Path
import wave

import numpy as np
from scipy.signal import resample_poly


ROOT = Path(__file__).resolve().parents[1]
SOUNDS = ROOT / "ArtSource" / "TrailAudio"
OUTPUT = ROOT / "ArtDirection" / "Trail-Audio-20261212.wav"
RATE = 24000
TIME = np.arange(20 * RATE) / RATE


def load(name):
    with wave.open(str(SOUNDS / (name + ".wav")), "rb") as src:
        assert src.getsampwidth() == 2 and src.getframerate() == RATE
        return np.frombuffer(src.readframes(src.getnframes()), "<i2").reshape(-1, src.getnchannels()) / 32768.


def main():
    rng = np.random.default_rng(412)
    mix = np.zeros((len(TIME), 2))
    # Move out from under the trees, then let the quiet pond fill the scene.
    for name, gain in [
        ("Canopy", [.73, .64, .30, .19, .15]),
        ("Dawn", [.52, .42, .32, .31, .41]),
        ("Lapping", [.02, .06, .47, .55, .57]),
    ]:
        level = np.interp(TIME, [0, 4.4, 8.2, 12.8, 20], gain)
        source = load(name)
        mix += source[np.arange(len(mix)) % len(source)] * level[:, None]

    def cue(name, at, gain, side=0., pitch=1.):
        source = load(name).ravel()
        sound = np.interp(np.arange(0, len(source), pitch), np.arange(len(source)), source)
        start = round(at * RATE)
        balance = np.sqrt([1 - side, 1 + side])
        mix[start:start + len(sound)] += gain * sound[:, None] * balance

    for ground, start, interval, takes, gain in [
        ("Leaves", .86, .45, [2, 1, 4, 0, 3], .42),
        ("Path", 3.18, .32, [3, 1, 4, 2, 0, 3, 4, 1], .53),
        ("Shingle", 5.82, .39, [3, 1, 0, 4], .41),
        ("Marsh", 7.48, .45, [1, 0, 4, 2], .42),
    ]:
        for step, take in enumerate(takes):
            pitch = (1.085 if interval < .34 else 1.) * rng.uniform(.94, 1.05)
            at = start + step * interval + rng.uniform(-.018, .018)
            cue(ground + str(take), at, gain * rng.uniform(.91, 1.), (-1) ** step * .14, pitch)
    cue("Discovery", 9.12, .56)
    cue("Snag", 12.57, .72, -.13)
    cue("Free", 13.80, .68, -.13)
    cue("Surface1", 15.1, .48, .35)
    cue("Surface2", 16.78, .71, .07, .92)
    cue("Surface0", 18.02, .43, -.23, 1.05)

    fade = np.minimum(np.clip(TIME / .44, 0, 1), np.clip((TIME[-1] - TIME) / .94, 0, 1))
    mix *= (.5 - .5 * np.cos(np.pi * fade))[:, None]
    peak = np.max(np.abs(resample_poly(mix, 4, 1, axis=0)))
    mix *= min(.84 / peak, .089 / np.sqrt(np.mean(mix ** 2)))
    pcm = np.rint(mix * 32767).astype("<i2")
    assert not np.any(pcm[[0, -1]]) and np.max(np.abs(mix)) < .9
    OUTPUT.parent.mkdir(exist_ok=True)
    with wave.open(str(OUTPUT), "wb") as dest:
        dest.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
        dest.writeframes(pcm.tobytes())
    print(f"TRAIL_AUDIO_PREVIEW {OUTPUT.name} length={len(mix) / RATE:.1f}s peak={np.max(np.abs(mix)):.3f}")


if __name__ == "__main__":
    main()
