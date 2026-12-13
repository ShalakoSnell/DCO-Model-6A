#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Results from a `measure-rig leftovers` recording folder.

    python3 tools/analyze_leftovers.py Recordings/leftovers_<date>

Needs numpy and scipy. Prints and saves leftovers.json:
  sustain curve        level at each SUSTAIN setting, relative to SUSTAIN 10
  VCF LFO depth        cutoff swing (octaves, peak to peak) at each VCF LFO setting
  LFO PWM depth        pulse width range at each DCO PWM setting
  self-osc start       time for self-oscillation to reach 90% of its level at low cutoff
  resonance, low cut   resonance peak height above the skirt at RES 8, low cutoff
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch


def load(folder, rec):
    fs, x = wavfile.read(folder / rec["file"])
    if x.dtype == np.int32:
        x = x / 2**31
    elif x.dtype == np.int16:
        x = x / 2**15
    x = np.asarray(x, dtype=np.float64)
    return fs, (x.mean(axis=1) if x.ndim > 1 else x)


def db(v):
    return 20 * np.log10(np.maximum(v, 1e-12))


def steps(rec):
    """(start, end, value) for each slider step while the note is held, in file seconds."""
    pre = rec["preroll_s"]
    sl = [(e["t"] + pre, e["value"]) for e in rec["events"] if "slider" in e]
    off = [e["t"] + pre for e in rec["events"] if "note_off" in e][-1]
    on = [e["t"] + pre for e in rec["events"] if "note_on" in e][0]
    out = []
    for i, (t, v) in enumerate(sl):
        start = max(t, on)
        end = sl[i + 1][0] if i + 1 < len(sl) else off
        out.append((start, end, v))
    return out


def seg(x, fs, a, b):
    return x[int(a * fs):int(b * fs)]


def inst_freq(x, fs, hop=0.01, win=0.04):
    """Frequency track of a near-sine (strongest FFT bin per frame, interpolated)."""
    n, h = int(win * fs), int(hop * fs)
    out = []
    w = np.hanning(n)
    for i in range(0, len(x) - n, h):
        X = np.abs(np.fft.rfft(x[i:i + n] * w, 4 * n))
        k = min(int(np.argmax(X[4:])) + 4, len(X) - 2)
        a, b, c = np.log(X[k - 1:k + 2] + 1e-20)
        p = 0.5 * (a - c) / (a - 2 * b + c)
        out.append((k + p) * fs / (4 * n))
    return np.array(out)


def pulse_widths(x, fs, f0=130.81):
    """Pulse width of each cycle (fraction high), from threshold crossings."""
    x = x - np.median(x)
    hi, lo = np.percentile(x, 95), np.percentile(x, 5)
    above = x > (hi + lo) / 2
    up = np.flatnonzero(~above[:-1] & above[1:])
    widths = []
    for a, b in zip(up[:-1], up[1:]):
        if 0.7 < (b - a) * f0 / fs < 1.3:
            widths.append(above[a:b].mean())
    return np.array(widths)


def main(folder):
    folder = Path(folder)
    m = json.loads((folder / "manifest.json").read_text())
    recs = {r["name"]: r for r in m["recordings"]}
    out = {"folder": folder.name}

    if "left_sustain_curve" in recs:
        r = recs["left_sustain_curve"]
        fs, x = load(folder, r)
        lv = [(v, float(db(np.sqrt(np.mean(seg(x, fs, a + 0.4, b - 0.05) ** 2))))) for a, b, v in steps(r)]
        top = lv[0][1]
        curve = {f"{v:g}": round(l - top, 2) for v, l in lv}
        out["sustain_db_vs_10"] = curve
        print("Sustain level vs SUSTAIN 10 (dB):")
        print("  " + "  ".join(f"{k}:{v:+.1f}" for k, v in curve.items()))

    for name in sorted(n for n in recs if n.startswith("left_vcf_lfo_")):
        r = recs[name]
        fs, x = load(folder, r)
        res = {}
        for a, b, v in steps(r):
            f = inst_freq(seg(x, fs, a + 0.5, b - 0.05), fs)
            o = np.log2(f)
            res[f"{v:g}"] = round(float(np.percentile(o, 98) - np.percentile(o, 2)), 3)
        out[name + "_octaves_pp"] = res
        print(f"{name}: cutoff swing, octaves peak to peak, by VCF LFO setting:")
        print("  " + "  ".join(f"{k}:{v:.2f}" for k, v in res.items()))

    if "left_pwm_lfo" in recs:
        r = recs["left_pwm_lfo"]
        fs, x = load(folder, r)
        res = {}
        for a, b, v in steps(r):
            w = pulse_widths(seg(x, fs, a + 0.5, b - 0.05), fs)
            res[f"{v:g}"] = [round(float(np.percentile(w, 2)), 3), round(float(np.percentile(w, 98)), 3)] if len(w) else None
        out["pwm_lfo_width_range"] = res
        print("LFO PWM: pulse width range (min, max) by DCO PWM setting:")
        print("  " + "  ".join(f"{k}:{v[0]:.2f}-{v[1]:.2f}" for k, v in res.items() if v))

    for name in sorted(n for n in recs if n.startswith("left_selfosc_start_")):
        r = recs[name]
        fs, x = load(folder, r)
        pre = r["preroll_s"]
        ons = [e["t"] + pre for e in r["events"] if "note_on" in e]
        offs = [e["t"] + pre for e in r["events"] if "note_off" in e]
        times = []
        for a, b in zip(ons, offs):
            s = seg(x, fs, a, b)
            hop = int(0.005 * fs)
            env = np.array([np.sqrt(np.mean(s[i:i + 4 * hop] ** 2)) for i in range(0, len(s) - 4 * hop, hop)])
            steady = np.median(env[len(env) // 2:])
            hit = np.flatnonzero(env >= 0.9 * steady)
            times.append(float(hit[0] * 0.005) if len(hit) else None)
        out[name + "_s"] = times
        print(f"{name}: time to 90% of self-oscillation level (s): " + ", ".join(f"{t:.3f}" if t is not None else "never" for t in times))

    for name in sorted(n for n in recs if n.startswith("left_noise_")):
        r = recs[name]
        fs, x = load(folder, r)
        on = [e["t"] + r["preroll_s"] for e in r["events"] if "note_on" in e][0]
        off = [e["t"] + r["preroll_s"] for e in r["events"] if "note_off" in e][0]
        f, p = welch(seg(x, fs, on + 0.3, off - 0.05), fs, nperseg=8192)
        band = (f > 15) & (f < 15000)
        k = int(np.argmax(np.where(band, p, 0)))
        skirt = p[(f > f[k] / 4) & (f < f[k] / 2)].mean()
        out[name] = {"peak_hz": float(f[k]), "peak_db": float(10 * np.log10(p[k] / skirt))}
        print(f"{name}: resonance peak {f[k]:.0f} Hz, {10 * np.log10(p[k] / skirt):.1f} dB above the skirt")

    (folder / "leftovers.json").write_text(json.dumps(out, indent=2))
    print(f"\nSaved {folder / 'leftovers.json'}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
