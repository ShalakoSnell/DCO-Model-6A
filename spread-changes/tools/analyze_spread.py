#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Voice-to-voice differences from a `measure-rig spread` recording folder.

    python3 tools/analyze_spread.py Recordings/spread_2026-11-27_201500

Needs numpy and scipy (pip3 install numpy scipy). Writes spread.json into the folder
and prints a per-voice table. Voices are named A-F in the order the 106 played them
(the first note of every recording is voice A); that order isn't the voice-board order.
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch

VOICES = "ABCDEF"
C3_HZ = 440 * 2 ** ((48 - 69) / 12)


def load(folder, rec):
    fs, x = wavfile.read(folder / rec["file"])
    if x.dtype == np.int32:
        x = x / 2**31
    elif x.dtype == np.int16:
        x = x / 2**15
    x = np.asarray(x, dtype=np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)  # mono sum of the recorded inputs
    return fs, x


def notes(rec):
    """(on, off) times in seconds from the start of the file, one per note."""
    pre = rec["preroll_s"]
    ons = [e["t"] + pre for e in rec["events"] if "note_on" in e]
    offs = [e["t"] + pre for e in rec["events"] if "note_off" in e]
    return list(zip(ons, offs))


def seg(x, fs, a, b):
    return x[int(a * fs):int(b * fs)]


def db(v):
    return 20 * np.log10(np.maximum(v, 1e-12))


def rms_db(x):
    return float(db(np.sqrt(np.mean(x**2))))


def spectrum(x, fs, pad=8):
    n = len(x)
    X = np.abs(np.fft.rfft(x * np.hanning(n), pad * n))
    return X, np.fft.rfftfreq(pad * n, 1 / fs)


def peak_freq(x, fs, fmin=20, fmax=20000):
    X, f = spectrum(x, fs)
    band = (f > fmin) & (f < fmax)
    k = int(np.argmax(np.where(band, X, 0)))
    a, b, c = np.log(X[k - 1:k + 2] + 1e-20)
    p = 0.5 * (a - c) / (a - 2 * b + c)
    return float((k + p) * (f[1] - f[0]))


def harmonics(x, fs, f0, count=40):
    X, f = spectrum(x, fs, pad=1)
    df = f[1] - f[0]
    out = []
    for k in range(1, count + 1):
        if k * f0 > fs / 2 * 0.9:
            break
        i = int(round(k * f0 / df))
        out.append(X[max(i - 3, 0):i + 4].max())
    return np.array(out)


def cents(a, b):
    return 1200 * np.log2(a / b)


def per_note(folder, rec, fn, start=0.3, end=0.05):
    fs, x = load(folder, rec)
    return [fn(seg(x, fs, on + start, off - end), fs) for on, off in notes(rec)]


def crossing(t, e, level, rising=True):
    """First time e crosses level (linear interpolation between frames)."""
    hit = e >= level if rising else e <= level
    i = int(np.argmax(hit))
    if i == 0 or not hit[i]:
        return t[i]
    a, b = e[i - 1], e[i]
    return t[i - 1] + (t[i] - t[i - 1]) * (level - a) / (b - a) if b != a else t[i]


def env_shape(x, fs, on, off, next_on):
    """Attack, decay and release times (ms) and sustain level (dB below peak) of one note."""
    hop = max(1, int(0.0005 * fs))
    s = seg(x, fs, on - 0.05, next_on - 0.05)
    win = int(round(fs / C3_HZ))  # exactly one cycle of C3, so the waveform itself adds no ripple
    e = np.sqrt(np.convolve(s**2, np.ones(win) / win, "same"))[::hop] * np.sqrt(2)
    t = np.arange(len(e)) * hop / fs - 0.05
    held = t < off - on
    peak_i = int(np.argmax(np.where(held, e, 0)))
    peak = e[peak_i]
    attack = crossing(t, e, 0.9 * peak) - crossing(t, e, 0.1 * peak)
    sus = np.median(e[(t > off - on - 0.25) & (t < off - on - 0.02)])
    target = sus + 0.1 * (peak - sus)  # 90% of the way from peak to sustain
    decay = crossing(t[peak_i:], e[peak_i:], target, rising=False) - t[peak_i]
    rel_t, rel_e = t[~held], e[~held]
    release = crossing(rel_t, rel_e, 0.1 * sus, False) - crossing(rel_t, rel_e, 0.9 * sus, False)
    return {"attack_ms": 1000 * attack, "decay_ms": 1000 * decay, "release_ms": 1000 * release,
            "sustain_db": float(db(sus) - db(peak)), "peak_db": float(db(peak))}


def pulse_width(x, fs, f0):
    """Fraction of each cycle spent above the midpoint between the high and low levels."""
    x = x - np.median(x)
    hi, lo = np.percentile(x, 95), np.percentile(x, 5)
    return float(np.mean(x > (hi + lo) / 2))


def by_voice(values, n=6):
    """12 per-note values -> per-voice mean over the two laps, plus lap-to-lap differences."""
    v = np.array(values, dtype=float)
    laps = v.reshape(-1, n)
    return laps.mean(axis=0), laps.max(axis=0) - laps.min(axis=0)


def relative(v):
    return v - v.mean()


def main(folder):
    folder = Path(folder)
    m = json.loads((folder / "manifest.json").read_text())
    recs = {r["name"]: r for r in m["recordings"]}
    out = {"folder": folder.name, "audio_device": m.get("audio_device"), "voices": list(VOICES),
           "note": "Offsets are relative to the average voice. Voice A = first note of each recording.",
           "measurements": {}}
    meas = out["measurements"]
    rows = {}
    warn = []

    # Cutoff per voice from self-oscillation (Hz, then cents from the average voice).
    cut_cents = []
    for name in sorted(n for n in recs if n.startswith("spread_selfosc_")):
        f = per_note(folder, recs[name], peak_freq)
        lvl = per_note(folder, recs[name], lambda s, fs: rms_db(s))
        fv, flap = by_voice(cents(np.array(f), np.exp(np.mean(np.log(f)))))
        lv, _ = by_voice(lvl)
        meas[name] = {"freq_hz": f, "cutoff_cents": fv.tolist(), "lap_diff_cents": flap.tolist(),
                      "level_db": relative(lv).tolist()}
        cut_cents.append(fv)
        if np.ptp(fv) < 3 * max(np.max(flap), 0.5):
            warn.append(f"{name}: voices aren't clearly different from lap to lap. Was POLY 1 on?")
    if cut_cents:
        rows["cutoff (cents)"] = np.mean(cut_cents, axis=0)

    # Level, pitch and brightness with the filter open.
    if "spread_saw_open" in recs:
        r = recs["spread_saw_open"]
        f0 = per_note(folder, r, lambda s, fs: peak_freq(s, fs, 60, 300))
        lvl = per_note(folder, r, lambda s, fs: rms_db(s))
        pv, _ = by_voice(cents(np.array(f0), C3_HZ))
        lv, _ = by_voice(lvl)
        meas["spread_saw_open"] = {"pitch_cents_vs_c3": pv.tolist(), "level_db": relative(lv).tolist()}
        rows["level (dB)"] = relative(lv)
        rows["pitch (cents)"] = relative(pv)
        open_level = relative(lv)
        f0_c3 = float(np.median(f0))
    else:
        open_level, f0_c3 = np.zeros(6), C3_HZ

    # Cutoff offset from saw harmonics above the cutoff (24 dB/oct slope), level removed.
    saw_cents = []
    for name in sorted(n for n in recs if n.startswith("spread_saw_cut")):
        H = np.array(per_note(folder, recs[name], lambda s, fs: harmonics(s, fs, f0_c3, 30)))
        Hv = np.array([H[i::6].mean(axis=0) for i in range(6)])
        ref = np.exp(np.log(Hv + 1e-12).mean(axis=0))
        floor = ref.max() * 10 ** (-70 / 20)
        top = db(ref) - db(ref.max())
        use = (top < -12) & (ref > floor)  # well above the cutoff, still above the noise
        if use.sum() < 3:
            continue
        diff = (db(Hv[:, use]) - db(ref[use])).mean(axis=1) - open_level
        c = relative(1200 * diff / 24)
        meas[name] = {"cutoff_cents": c.tolist(), "harmonics_used": int(use.sum())}
        saw_cents.append(c)
    if saw_cents:
        rows["cutoff, saw (cents)"] = np.mean(saw_cents, axis=0)

    # Resonance peak per voice from noise.
    if "spread_noise_cut5_res8" in recs:
        r = recs["spread_noise_cut5_res8"]

        psd = per_note(folder, r, lambda s, fs: welch(s, fs, nperseg=8192))
        f = psd[0][0]
        P = np.array([p for _, p in psd])
        peaks, heights = [], []
        for v in range(6):
            pv = P[v::6].mean(axis=0)  # both laps of this voice
            band = (f > 50) & (f < 15000)
            k = int(np.argmax(np.where(band, pv, 0)))
            skirt = pv[(f > f[k] / 4) & (f < f[k] / 2)].mean()
            peaks.append(f[k])
            heights.append(10 * np.log10(pv[k] / skirt))
        fv, hv = np.array(peaks), np.array(heights)
        meas["spread_noise_cut5_res8"] = {"peak_hz": fv.tolist(), "peak_height_db": relative(hv).tolist()}
        rows["resonance (dB)"] = relative(hv)

    if "spread_pulse_pwm5" in recs:
        pw = per_note(folder, recs["spread_pulse_pwm5"], lambda s, fs: pulse_width(s, fs, f0_c3))
        wv, _ = by_voice(pw)
        meas["spread_pulse_pwm5"] = {"pulse_width": wv.tolist()}
        rows["pulse width (%)"] = 100 * relative(wv)

    if "spread_env" in recs:
        r = recs["spread_env"]
        fs, x = load(folder, r)
        ns = notes(r)
        shapes = []
        for i, (on, off) in enumerate(ns):
            nxt = ns[i + 1][0] if i + 1 < len(ns) else len(x) / fs
            shapes.append(env_shape(x, fs, on, off, nxt))
        env = {}
        for key in ["attack_ms", "decay_ms", "release_ms", "sustain_db", "peak_db"]:
            v, _ = by_voice([s[key] for s in shapes])
            env[key] = v.tolist()
        meas["spread_env"] = env
        rows["env attack (%)"] = 100 * (np.array(env["attack_ms"]) / np.mean(env["attack_ms"]) - 1)
        rows["env release (%)"] = 100 * (np.array(env["release_ms"]) / np.mean(env["release_ms"]) - 1)
        rows["sustain (dB)"] = relative(np.array(env["sustain_db"]))

    out["summary"] = {k: [round(float(x), 2) for x in v] for k, v in rows.items()}
    out["warnings"] = warn
    (folder / "spread.json").write_text(json.dumps(out, indent=2))

    print(f"{'':22}" + "".join(f"{v:>8}" for v in VOICES) + "    spread")
    for k, v in rows.items():
        print(f"{k:22}" + "".join(f"{x:8.2f}" for x in v) + f"  {np.ptp(v):8.2f}")
    for w in warn:
        print("WARNING:", w)
    print(f"\nSaved {folder / 'spread.json'}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
