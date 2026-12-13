#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Voice-to-voice differences from a `measure-rig spread` recording folder.

    python3 tools/analyze_spread.py Recordings/spread_2026-11-27_201500

Needs numpy and scipy (pip3 install numpy scipy). Writes spread.json into the folder
and prints a per-voice table. Voices are named A-F in the order the 106 played them
Each key the rig plays keeps its own voice on the 106, so voices are named by their key
(C3, D3, ...). That's not the voice-board order.
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch

NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def note_hz(n):
    return 440 * 2 ** ((n - 69) / 12)


def note_name(n):
    return f"{NAMES[n % 12]}{n // 12 - 1}"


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
    """(solo_start, off, key, on) for each measured note, in seconds from the start of the file.

    Notes that overlap form a group; the one released last is measured, from the moment the
    others have all been let go (solo_start). A note on its own is measured from its start."""
    pre = rec["preroll_s"]
    open_, spans = {}, []
    for e in sorted(rec["events"], key=lambda e: (e["t"], "note_on" in e)):
        if "note_on" in e:
            open_[e["note_on"]] = e["t"]
        elif "note_off" in e and e["note_off"] in open_:
            spans.append((open_.pop(e["note_off"]), e["t"], e["note_off"]))
    spans.sort()
    out, group = [], []

    def flush():
        if group:
            *others, last = sorted(group, key=lambda s: s[1])
            solo = max((o[1] for o in others), default=last[0])
            out.append((solo + pre, last[1] + pre, last[2], last[0] + pre))

    for span in spans:
        if group and span[0] >= max(g[1] for g in group):
            flush()
            group = []
        group.append(span)
    flush()
    return out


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


def cents(a, b):
    return 1200 * np.log2(a / b)


def per_note(folder, rec, fn, end=0.05):
    """fn(segment, fs, key) for the part of every note where it sounds alone and steady."""
    fs, x = load(folder, rec)
    out = []
    for solo, off, key, on in notes(rec):
        start = solo + 0.15 if solo > on else on + 0.3  # gate closes fast after the chord
        out.append(fn(seg(x, fs, start, off - end), fs, key))
    return out


def fit_with_drift(values, times, n=6):
    """Per-voice offsets with a slow drift over the recording removed.

    The 106's filter keeps settling for tens of seconds after a change, so a smooth curve
    in time (quadratic plus a fast settle) is fitted together with one offset per voice.
    Returns (offsets relative to their mean, residual per note)."""
    v, t = np.asarray(values, float), np.asarray(times, float)
    t = t - t[0]
    voice = np.zeros((len(v), n))
    voice[np.arange(len(v)), np.arange(len(v)) % n] = 1
    drift = np.column_stack([t, t**2, np.exp(-t / 4)])
    A = np.hstack([voice, drift])
    coef, *_ = np.linalg.lstsq(A, v, rcond=None)
    off = coef[:n]
    return off - off.mean(), v - A @ coef


def crossing(t, e, level, rising=True):
    """First time e crosses level (linear interpolation between frames)."""
    hit = e >= level if rising else e <= level
    i = int(np.argmax(hit))
    if i == 0 or not hit[i]:
        return t[i]
    a, b = e[i - 1], e[i]
    return t[i - 1] + (t[i] - t[i - 1]) * (level - a) / (b - a) if b != a else t[i]


def env_shape(x, fs, off, next_on, f0):
    """Sustain level (dBFS) and release time (ms, 90% to 10%) of one note held alone."""
    hop = max(1, int(0.0005 * fs))
    s = seg(x, fs, off - 0.8, next_on - 0.05)
    win = int(round(fs / f0))  # exactly one cycle of the note, so the waveform adds no ripple
    e = np.sqrt(np.convolve(s**2, np.ones(win) / win, "same"))[::hop] * np.sqrt(2)
    t = np.arange(len(e)) * hop / fs - 0.8
    sus = np.median(e[(t > -0.7) & (t < -0.05)])
    rel_t, rel_e = t[t >= 0], e[t >= 0]
    release = crossing(rel_t, rel_e, 0.1 * sus, False) - crossing(rel_t, rel_e, 0.9 * sus, False)
    return {"release_ms": 1000 * release, "sustain_db": float(db(sus))}


def pulse_width(x, fs, f0):
    """Fraction of each cycle spent above the midpoint between the high and low levels."""
    x = x - np.median(x)
    hi, lo = np.percentile(x, 95), np.percentile(x, 5)
    return float(np.mean(x > (hi + lo) / 2))


def by_voice(values, n=6):
    """Per-note values -> per-voice mean over the laps, plus lap-to-lap differences."""
    v = np.array(values, dtype=float)
    laps = v.reshape(-1, n)
    return laps.mean(axis=0), laps.max(axis=0) - laps.min(axis=0)


def relative(v):
    return v - v.mean()


def main(folder):
    folder = Path(folder)
    m = json.loads((folder / "manifest.json").read_text())
    recs = {r["name"]: r for r in m["recordings"]}
    first = next(iter(recs.values()))
    keys = [k for _, _, k, _ in notes(first)][:6]
    voices = [note_name(k) for k in keys]
    if len(set(keys)) < len(keys):
        print("NOTE: these recordings repeat one key. The 106 gives a repeated key the same voice,")
        print("      so they can't separate the voices. Record again with the current measure-rig.\n")
    out = {"folder": folder.name, "audio_device": m.get("audio_device"), "voices": voices,
           "note": "Offsets are relative to the average voice. Each voice is named by the key that played it.",
           "measurements": {}}
    meas = out["measurements"]
    rows = {}
    warn = []

    def times(rec):
        return [on for _, _, _, on in notes(rec)]

    # Cutoff per voice from self-oscillation, with the filter's slow settling removed.
    cut_cents = []
    for name in sorted(n for n in recs if n.startswith("spread_selfosc_")):
        r = recs[name]
        f = np.array(per_note(folder, r, lambda s, fs, k: peak_freq(s, fs)))
        lvl = per_note(folder, r, lambda s, fs, k: rms_db(s))
        c = cents(f, np.exp(np.mean(np.log(f))))
        off, resid = fit_with_drift(c, times(r))
        loff, _ = fit_with_drift(lvl, times(r))
        meas[name] = {"freq_hz": f.tolist(), "cutoff_cents": off.tolist(), "level_db": loff.tolist(),
                      "residual_cents_rms": float(np.sqrt(np.mean(resid**2)))}
        cut_cents.append(off)
        # Same key, same voice? Each lap on its own should show the same per-key pattern.
        laps = (off[np.arange(len(c)) % 6] + resid).reshape(-1, 6)
        lap_diff = float(np.max(np.ptp(laps, axis=0)))
        meas[name]["lap_disagreement_cents"] = lap_diff
        print(f"{name}: voices spread {np.ptp(off):.2f} cents, laps disagree by up to {lap_diff:.2f} cents")
        if lap_diff > np.ptp(off) / 3:
            warn.append(f"{name}: a key didn't get the same voice every lap (or voices barely differ); "
                        "per-key results may be mixed up.")
    if cut_cents:
        rows["cutoff (cents)"] = np.mean(cut_cents, axis=0)
        rows["level, self-osc (dB)"] = np.mean([meas[n]["level_db"] for n in meas if "selfosc" in n], axis=0)

    # Level and pitch with the filter open.
    if "spread_saw_open" in recs:
        r = recs["spread_saw_open"]
        p = per_note(folder, r, lambda s, fs, k: cents(peak_freq(s, fs, note_hz(k) * 0.8, note_hz(k) * 1.25), note_hz(k)))
        lvl = per_note(folder, r, lambda s, fs, k: rms_db(s))
        pv, _ = by_voice(p)
        lv, _ = fit_with_drift(lvl, times(r))
        meas["spread_saw_open"] = {"pitch_cents": pv.tolist(), "level_db": lv.tolist()}
        rows["level (dB)"] = lv
        rows["pitch (cents)"] = relative(pv)

    # Resonance peak per voice from noise: peak height above the skirt, per note, drift removed.
    if "spread_noise_cut5_res8" in recs:
        r = recs["spread_noise_cut5_res8"]

        def res_peak(s, fs, k):
            f, p = welch(s, fs, nperseg=1024)
            band = (f > 50) & (f < 15000)
            i = int(np.argmax(np.where(band, p, 0)))
            skirt = p[(f > f[i] / 4) & (f < f[i] / 2)].mean()
            return f[i], 10 * np.log10(p[i] / skirt)

        res = per_note(folder, r, res_peak)
        hv, _ = fit_with_drift([h for _, h in res], times(r))
        fv, _ = by_voice([f for f, _ in res])
        meas["spread_noise_cut5_res8"] = {"peak_hz": fv.tolist(), "peak_height_db": hv.tolist()}
        rows["resonance (dB)"] = hv

    if "spread_pulse_pwm5" in recs:
        pw = per_note(folder, recs["spread_pulse_pwm5"], lambda s, fs, k: pulse_width(s, fs, note_hz(k)))
        wv, _ = by_voice(pw)
        meas["spread_pulse_pwm5"] = {"pulse_width": wv.tolist()}
        rows["pulse width (%)"] = 100 * relative(wv)

    if "spread_env" in recs:
        r = recs["spread_env"]
        fs, x = load(folder, r)
        ns = notes(r)
        shapes = []
        for i, (solo, off, key, on) in enumerate(ns):
            nxt = ns[i + 1][3] if i + 1 < len(ns) else len(x) / fs
            shapes.append(env_shape(x, fs, off, nxt, note_hz(key)))
        rel, _ = by_voice([s["release_ms"] for s in shapes])
        sus, _ = fit_with_drift([s["sustain_db"] for s in shapes], [n[3] for n in ns])
        meas["spread_env"] = {"release_ms": rel.tolist(), "sustain_level_db": sus.tolist()}
        rows["env release (%)"] = 100 * (rel / rel.mean() - 1)
        rows["env sustain level (dB)"] = sus

    out["summary"] = {k: [round(float(x), 2) for x in v] for k, v in rows.items()}
    out["warnings"] = warn
    (folder / "spread.json").write_text(json.dumps(out, indent=2))

    print(f"{'':22}" + "".join(f"{v:>8}" for v in voices) + "    spread")
    for k, v in rows.items():
        print(f"{k:22}" + "".join(f"{x:8.2f}" for x in v) + f"  {np.ptp(v):8.2f}")
    for w in warn:
        print("WARNING:", w)
    print(f"\nSaved {folder / 'spread.json'}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
