"""Original procedural trail foley for Wildwater. Requires numpy and scipy.

Run from the project root with python Tools/build_trail_audio.py. Every take is
seeded separately. The manifest reports measurements of the finished PCM.
"""
from functools import lru_cache
import json
from pathlib import Path
import wave
from zlib import crc32

import numpy as np
from scipy import signal


RATE = 24000
TAU = 2 * np.pi
OUT = Path(__file__).resolve().parents[1] / "ArtSource" / "TrailAudio"
LOOPS = {"Canopy": 19.4, "Lapping": 16.6, "Dawn": 28.7}
SURFACES = ("Path", "Leaves", "Shingle", "Marsh")


def grid(seconds):
    return np.arange(round(seconds * RATE)) / RATE


def smooth(x):
    v = np.clip(x, 0, 1)
    return v * v * (3 - 2 * v)


def env(t, at, attack, decay):
    age = np.maximum(0., t - at)
    return smooth(age / attack) * np.exp(-age / decay)


@lru_cache(maxsize=100)
def band(lo, hi):
    return signal.butter(2, (lo, hi), fs=RATE, btype="band", output="sos")


def noise(rng, t, lo, hi):
    # Warm up the IIR with the end of this very take for seamless wind.
    raw = rng.normal(size=t.size)
    tail = min(len(raw), RATE // 2)
    x = signal.sosfilt(band(lo, hi), np.r_[raw[-tail:], raw])[tail:]
    return x / np.std(x)


def swell(rng, t, period):
    # Random smooth curves on a circular timeline.
    count = max(3, round(len(t) / (period * RATE)))
    anchors = rng.uniform(.15, 1, count)
    pos = t * (RATE * count / len(t))
    idx = np.floor(pos).astype(int)
    return anchors[idx % count] + smooth(pos - idx) * (anchors[(idx + 1) % count] - anchors[idx % count])


def place(dest, sound, time, gain=1.):
    # Wrap tails into the beginning. One-shots are faded after mixing.
    i = round(time * RATE) % len(dest)
    n = min(len(sound), len(dest) - i)
    dest[i:i + n] += gain * sound[:n]
    if n < len(sound):
        dest[:len(sound) - n] += gain * sound[n:]


def pan(dest, sound, time, side, gain):
    for ch, sign in enumerate((-1, 1)):
        place(dest[ch], sound, time - sign * side * .00028, gain * np.sqrt((1 + side * sign) * .5))


def grit(rng, x, at, width, count, gain, center):
    # Each particle is a differently damped contact with the sole.
    for _ in range(count):
        t = grid(.040)
        c = rng.uniform(.65, 1.45) * center
        decay = rng.uniform(.001, .006)
        tick = rng.normal(size=len(t)) * .42 + np.sin(TAU * c * t)
        tick *= env(t, 0., .0006, decay)
        location = at + rng.beta(1.1, 2.5) * width
        place(x, tick, location, rng.uniform(.15, 1.) * gain)


def drops(rng, x, at, width, count, gain):
    # Short, rising air-cavity resonances in an otherwise aperiodic splash.
    t = grid(.086)
    for _ in range(count):
        f = rng.uniform(320, 1580)
        lifetime = rng.uniform(.004, .017)
        ringing = np.sin(TAU * f * t * (1. + rng.uniform(2, 8) * t))
        ringing += rng.normal(size=len(t)) * .115
        place(x, ringing * env(t, 0, .0012, lifetime), at + width * rng.beta(1.1, 1.8),
              gain * rng.uniform(.1, 1.) * np.sqrt(600 / f))


def foot(rng, ground):
    t = grid(.48)
    heel = rng.uniform(.029, .052)
    toe = heel + rng.uniform(.065, .132)
    body = noise(rng, t, 55, rng.integers(125, 180))
    sole = noise(rng, t, 170, 410)
    shift = noise(rng, t, 470, 2850)
    # Heel loads the ground before the weight rolls to the forefoot.
    x = body * (env(t, heel, .009, .040) + .53 * env(t, toe, .013, .060))
    x += sole * (.41 * env(t, heel, .005, .05) + .33 * env(t, toe, .021, .044))
    x += shift * (.073 * env(t, .003, .013, .06) + .14 * env(t, toe, .012, .057))
    if ground == "Path":
        x += .36 * noise(rng, t, 380, 1150) * env(t, heel, .003, .038)
        grit(rng, x, heel, .15, 27, .23, 1700)
        grit(rng, x, toe, .12, 21, .14, 2100)
    elif ground == "Leaves":
        x *= .72
        x += .32 * noise(rng, t, 650, 4100) * swell(rng, t, .012) * env(t, .015, .043, .17)
        grit(rng, x, .022, .21, 96, .32, 2400)
        grit(rng, x, toe, .23, 48, .24, 1300)
    elif ground == "Shingle":
        x += noise(rng, t, 350, 950) * .46 * env(t, heel, .004, .045)
        grit(rng, x, heel, .23, 52, .52, 1120)
        grit(rng, x, toe, .13, 24, .40, 1850)
        drops(rng, x, toe + .018, .14, 7, .095)
    else:
        x *= .84
        x += noise(rng, t, 210, 720) * .39 * env(t, heel, .018, .10)
        x += shift * .26 * env(t, toe, .033, .07)
        drops(rng, x, heel, .18, 31, .30)
        drops(rng, x, toe, .23, 13, .21)
    return x


def wash(rng, seconds=1.32, force=1.):
    t = grid(seconds)
    x = noise(rng, t, 85, 330) * env(t, .007, .012 * force, .106)
    x += .65 * noise(rng, t, 310, 1090) * env(t, .024, .022 * force, .155)
    x += .39 * noise(rng, t, 1200, 4400) * swell(rng, t, .025) * env(t, .039, .038 * force, .215)
    for _ in range(14):
        a = rng.uniform(.07, .64)
        x += noise(rng, t, 600, 2500) * (1 - a) * .20 * env(t, a, .002, .021)
    drops(rng, x, .038, .47, 115, .26)
    drops(rng, x, .24, .70, 28, .105)
    return x * smooth((seconds - t) / .15)


def birdsong(rng, length, start, end):
    t = grid(length)
    age = t / length
    pitch = start + (end - start) * smooth(age)
    pitch += np.sin(age * np.pi) * rng.uniform(-210, 370)
    pitch *= 1 + .017 * np.sin(85 * t) + .003 * np.sin(215 * t)
    phase = np.cumsum(TAU * pitch / RATE)
    throat = np.sin(phase) + .09 * np.sin(2 * phase) + .035 * noise(rng, t, 1300, 3700)
    return throat * np.sin(age * np.pi) ** 1.3 * (.83 + .17 * np.cos(117 * t))


def landscape(rng, name):
    t = grid(LOOPS[name])
    # Shared low frequencies anchor the stereo image. Independent leaf,
    # ripple and air details at the sides preserve space on headphones.
    air = noise(rng, t, 78, 265) * (.25 + swell(rng, t, 2.1))
    stereo = np.empty((2, len(t)))
    for channel in stereo:
        channel[:] = .47 * air + .25 * noise(rng, t, 125, 360) * swell(rng, t, 1.6)
        channel += .20 * noise(rng, t, 380, 1050) * swell(rng, t, 1.1)
        if name == "Canopy":
            channel += .21 * noise(rng, t, 870, 2470) * swell(rng, t, .92) * swell(rng, t, .21)
            channel += .11 * noise(rng, t, 2350, 5000) * swell(rng, t, .74)
        elif name == "Lapping":
            channel *= .68
            channel += noise(rng, t, 260, 620) * .32 * swell(rng, t, .7)
            channel += noise(rng, t, 840, 2580) * .18 * swell(rng, t, .48)
        else:
            channel += noise(rng, t, 280, 630) * .13 * swell(rng, t, 1.5)
    if name == "Canopy":
        for _ in range(38):
            u = grid(.68)
            rustle = noise(rng, u, 900, 4400) * env(u, .001, .09, .127) * swell(rng, u, .024)
            grit(rng, rustle, .052, .35, 18, .48, 1650)
            pan(stereo, rustle, rng.uniform(0, LOOPS[name]), rng.uniform(-.98, .98), rng.uniform(.14, .60))
    elif name == "Lapping":
        for _ in range(24):
            u = grid(1.62)
            ripple = noise(rng, u, 285, 1060) * env(u, .004, .19, .26)
            ripple += noise(rng, u, 1350, 3550) * .42 * env(u, .05, .14, .34) * swell(rng, u, .08)
            drops(rng, ripple, .16, 1.15, 37, .74)
            pan(stereo, ripple, rng.uniform(0, LOOPS[name]), rng.uniform(-.94, .94), rng.uniform(.57, 1.15))
    else:
        # Subdued answering song across the water, with two distant reflections.
        for at, side, f, gain, notes in [
            (1.7, -.65, 1730, .89, 4), (5.33, .67, 2310, .52, 3), (10.83, -.5, 1620, .64, 2),
            (17.2, .22, 2330, .42, 5), (22.61, -.7, 1750, .79, 4), (25.38, .68, 2140, .37, 2),
        ]:
            for _ in range(notes):
                length = rng.uniform(.066, .221)
                voice = birdsong(rng, length, f * rng.uniform(.72, 1.12), f * rng.uniform(.79, 1.23))
                for delay, pos, amp in [(0, side, 1.), (.084, -side, .28), (.172, side / 2, .14)]:
                    pan(stereo, voice, at + delay, pos, gain * amp)
                at += length + rng.uniform(.025, .141)
        for _ in range(21):
            drip = np.zeros(round(.34 * RATE))
            drops(rng, drip, .035, .11, 3, .8)
            pan(stereo, drip, rng.uniform(0, LOOPS[name]), rng.uniform(-.98, .98), .52)
    return stereo


def snag(rng, released):
    t = grid(.68)
    x = .45 * noise(rng, t, 160, 580) * env(t, .011, .002, .029)
    x += noise(rng, t, 710, 2400) * .22 * env(t, .019, .003, .026)
    if released:
        # Sudden loss of load, ring of the blank and water shaken off the line.
        x += .44 * np.sin(TAU * (393 - 540 * t) * t) * env(t, .008, .002, .054)
        x += .20 * noise(rng, t, 270, 1020) * env(t, .073, .031, .102)
        drops(rng, x, .09, .33, 39, .108)
    else:
        # A dull stopped tap, then the irregular creak of increasing load.
        x += .54 * np.sin(TAU * 99 * t) * env(t, .014, .004, .057)
        x += noise(rng, t, 260, 610) * .23 * env(t, .137, .031, .143) * swell(rng, t, .012)
        x += .14 * np.sin(TAU * t * (154 + 78 * t)) * swell(rng, t, .021) * env(t, .074, .056, .17)
        grit(rng, x, .118, .29, 23, .068, 610)
    return x


def discovery(rng):
    t = grid(2.94)
    x = noise(rng, t, 150, 710) * env(t, .007, .24, .67) * .045
    # Felt strikes on tuned wood. A soft, slightly detuned open fifth follows.
    for at, freq, amp in [(.025, 293.665, .29), (.21, 440., .27), (.493, 659.255, .16), (.55, 220., .12)]:
        for delay, level in [(0., 1.), (.089, .21), (.177, .086)]:
            age = t - at - delay
            for ratio, partial, decay in [(1., 1., .44), (2.007, .2, .24), (3.966, .11, .08)]:
                x += amp * partial * level * np.sin(TAU * freq * ratio * age) * env(age, 0., .014, decay)
        x += amp * .18 * noise(rng, t, 265, 1050) * env(t, at, .002, .025)
    drops(rng, x, .27, 1.43, 51, .033)
    return x


def emit(name, generator, *args):
    rng = np.random.default_rng(crc32(name.encode("ascii")))
    looping = name in LOOPS
    audio = np.atleast_2d(generator(rng, *args)).T.copy()
    audio -= audio.mean(axis=0)
    if not looping:
        time = np.arange(len(audio)) / RATE
        audio *= (smooth(time / .003) * smooth((time[-1] - time) / .065))[:, None]
    else:
        # Move the cut to a low-slope sample without altering the sound.
        steps = np.max(np.abs(np.diff(audio[:RATE], axis=0)), axis=1)
        audio = np.roll(audio, -1 - int(np.argmin(steps)), axis=0)
    target = .054 if looping else .08
    peak_limit = .33 if looping else .51
    audio *= min(target / np.sqrt(np.mean(audio ** 2)), peak_limit / np.max(np.abs(audio)))
    path = OUT / (name + ".wav")
    with wave.open(str(path), "wb") as sink:
        sink.setparams((audio.shape[1], 2, RATE, 0, "NONE", "not compressed"))
        sink.writeframes(np.rint(audio * 32767).astype("<i2").tobytes())
    # Audit the decoded file, including peaks between the actual PCM samples.
    with wave.open(str(path), "rb") as wav:
        channels = wav.getnchannels()
        pcm = np.frombuffer(wav.readframes(wav.getnframes()), "<i2").reshape(-1, channels) / 32768.
        assert wav.getsampwidth() == 2 and wav.getframerate() == RATE
    true_peak = np.max(np.abs(signal.resample_poly(pcm, 4, 1, axis=0)))
    entry = dict(name=name, looping=looping, channels=channels, seconds=round(len(pcm) / RATE, 4),
                 file_bytes=path.stat().st_size, peak=round(float(np.max(np.abs(pcm))), 6),
                 rms=round(float(np.sqrt(np.mean(pcm ** 2))), 6), true_peak_4x=round(float(true_peak), 6),
                 dc=round(float(np.max(np.abs(pcm.mean(axis=0)))), 7))
    if looping:
        cut = np.max(np.abs(pcm[-1] - pcm[0]))
        p99 = np.quantile(np.abs(np.diff(pcm, axis=0)), .99)
        entry.update(cut_step=round(float(cut), 7), p99_step=round(float(p99), 7))
        assert cut < p99 and cut < .002, entry
    else:
        assert not np.any(pcm[[0, -1]]), entry
    assert true_peak < .65 and entry["dc"] < .002 and .01 < entry["rms"] <= .09, entry
    print(json.dumps(entry))
    return entry


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    bank = [emit(f"{surface}{i}", foot, surface) for surface in SURFACES for i in range(5)]
    bank += [emit(f"Surface{i}", wash, 1.32, .85 + i * .45) for i in range(3)]
    bank += [emit("Snag", snag, False), emit("Free", snag, True), emit("Discovery", discovery)]
    bank += [emit(name, landscape, name) for name in LOOPS]
    size = sum(cue["file_bytes"] for cue in bank)
    assert size < 8 * 1024 ** 2, size
    metadata = {"rate": RATE, "total_bytes": size, "sounds": bank}
    (OUT / "manifest.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf8")
    print("TRAIL_AUDIO_READY", len(bank), size)


if __name__ == "__main__":
    main()
