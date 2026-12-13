#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Re-render a measure-rig session (spread, leftovers, ...) through the engine, so analyze_spread.py can compare.

    g++ -O2 -std=c++17 -o render_script tools/render_script.cpp Sources/SynthCore/engine/Synth.cpp
    python3 tools/render_spread.py Recordings/spread_<date> Renders/spread_engine [quality 0|1|2] [Param=value ...]
    python3 tools/analyze_spread.py Renders/spread_engine

Set RENDER_SCRIPT to the render_script binary if it isn't in the current folder.
"""
import json, os, subprocess, sys, shutil
from pathlib import Path
src, out, quality = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else "2"
extra = sys.argv[4:]  # extra "param Name value" pairs as Name=value
out.mkdir(parents=True, exist_ok=True)
m = json.loads((src / "manifest.json").read_text())
SLIDERS = {"lfo_rate": "LfoRate", "lfo_delay": "LfoDelay", "dco_lfo": "DcoLfo", "dco_pwm": "DcoPwm",
           "dco_noise": "DcoNoise", "vcf_freq": "VcfFreq", "vcf_res": "VcfRes", "vcf_env": "VcfEnv",
           "vcf_lfo": "VcfLfo", "vcf_kybd": "VcfKybd", "vca_level": "VcaLevel", "env_a": "EnvA",
           "env_d": "EnvD", "env_s": "EnvS", "env_r": "EnvR", "dco_sub": "DcoSub"}


def params(p):
    q = {"LfoRate": p["lfo_rate"]/10, "LfoDelay": p["lfo_delay"]/10, "DcoRange": {"16'":0,"8'":1,"4'":2}[p["range"]],
         "DcoLfo": p["dco_lfo"]/10, "DcoPwm": p["dco_pwm"]/10, "DcoPwmMode": 1 if p["pwm_source"]=="MAN" else 0,
         "DcoPulse": int(p["pulse"]), "DcoSaw": int(p["saw"]), "DcoSub": p["dco_sub"]/10, "DcoNoise": p["dco_noise"]/10,
         "Hpf": p["hpf"], "VcfFreq": p["vcf_freq"]/10, "VcfRes": p["vcf_res"]/10, "VcfEnvPol": int(p["vcf_env_polarity"]=="-"),
         "VcfEnv": p["vcf_env"]/10, "VcfLfo": p["vcf_lfo"]/10, "VcfKybd": p["vcf_kybd"]/10, "VcaMode": int(p["vca_mode"]=="GATE"),
         "VcaLevel": p["vca_level"]/10, "EnvA": p["env_a"]/10, "EnvD": p["env_d"]/10, "EnvS": p["env_s"]/10, "EnvR": p["env_r"]/10,
         "Chorus": {"off":0,"I":1,"II":2,"I+II":3}.get(p["chorus"],0)}
    for e in extra:
        k, v = e.split("="); q[k] = float(v)
    return q
for r in m["recordings"]:
    lines = ["rate 48000", f"length {r['preroll_s'] + r['length_s'] + 0.6}"]
    lines += [f"param {k} {v}" for k, v in params(r["panel"]).items()]
    for e in r["events"]:
        t = e["t"] + r["preroll_s"]
        if "note_on" in e: lines.append(f"at {t:.4f} on {e['note_on']}")
        elif "note_off" in e: lines.append(f"at {t:.4f} off {e['note_off']}")
        elif "slider" in e: lines.append(f"at {t:.4f} set {SLIDERS[e['slider']]} {e['value'] / 10}")
    (out / (r["name"] + ".txt")).write_text("\n".join(lines) + "\n")
    subprocess.run([os.environ.get("RENDER_SCRIPT", "./render_script"), str(out / (r["name"] + ".txt")), str(out / r["file"]), quality], check=True)
shutil.copy(src / "manifest.json", out / "manifest.json")
