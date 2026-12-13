# DCO Model 6A

A six-voice DCO polysynth modelled on a real Roland Juno-106: not on schematics or memory, but on recordings of one specific, working instrument.

![DCO Model 6A VST3 panel](docs/plugin.png)

## How it sounds like the real thing

The 106 was driven over MIDI SysEx by a measurement rig that set every slider and switch, played test notes, and recorded the results: 95 recordings covering the filter, resonance, envelopes, oscillators, high-pass filter, chorus, LFO and voice-to-voice differences. The engine was then tuned against those recordings until it matched:

- filter cutoff curve within about 3%, envelopes within 2%, chorus rates and depths within 1%
- the real envelope shapes (a linear attack, not the textbook curve), the real filter range, the phase-locked pulse wave, the chorus's own filtering and hiss
- small per-voice differences, slow drift and thermal noise, so six voices don't sound like one copied six times

The **Engine** switch lets you hear the difference: **Basic** is the model as it was before measuring, **Eco** is the measured model, and **Real** (default) is the measured model with heavier anti-aliasing. Side by side against the hardware, Basic sounds like a generic plugin; Real is very close to the 106.

## Built with AI

This project was built with Claude, an AI model made by Anthropic. Claude wrote the code (the sound engine, the Mac app, the VST3 plugin, and the measurement rig, `measure-rig`) and did the analysis. Shalako provided the Juno-106 and the studio, ran every measurement session, listened and compared against the hardware at each step, and decided what to keep, change and release. The authenticity comes from the measurements and the listening, not from guesswork.

## Legal

DCO Model 6A is free software under the GNU GPL v3 or later (see `LICENSE`). It is an independent project, not affiliated with or endorsed by Roland Corporation. Roland and Juno-106 are trademarks of Roland Corporation, used here only to say which instrument was measured. No Roland code, firmware, samples or artwork are included: the sound is produced by an original engine fitted to measurements.

## What's here

The sound engine (`Sources/SynthCore`) is plain C++ and runs anywhere with a C++17 compiler: the Mac app, the VST3 plugin and, next, a Raspberry Pi Zero 2 W. The Mac app (`Sources/DCOModel6A`) adds a vintage-style panel, a playable keyboard, CoreAudio output and CoreMIDI input. On top of the measured core there are optional extras (a second oscillator, envelope and LFO, and an 8-slot mod matrix), all off by default so the core sounds exactly as measured.

## Mac app

![Mac app, CORE page](docs/app-core.png)

## Build and run

Needs Xcode or the Xcode Command Line Tools (Swift 5.9 or newer, macOS 13+).

```
cd DCOModel6A
swift run -c release DCOModel6A
```

The first build takes a minute or two. To open it in Xcode instead: `open Package.swift`, choose the **DCOModel6A** scheme and press Run (set the scheme to Release for the honest CPU number).

## Playing it

- **PAGE: CORE / EXTRAS** switches between the main panel and the extras.

- **Mouse:** click or drag across the on-screen keyboard.
- **Computer keys:** `A W S E D F T G Y H U J K O L P ; '` play C to F; `Z` / `X` change octave. Cmd shortcuts still work.
- **MIDI:** any connected MIDI keyboard or knob controller is picked up automatically, including when plugged in later.
- **Faders:** drag up or down, double-click to reset. Hover for a description and the MIDI CC number.
- **ENGINE: Basic / Eco / Real** (top right): Basic is the original model from before the hardware was measured, lightest on CPU. Eco is the measured model with 2x oversampled voices. Real (default) is the measured model with 4x voices and the HPF and chorus at 2x, for the least aliasing. Switching silences held notes.
- **Panic** stops everything.

## Extras (EXTRAS page)

Everything on the EXTRAS page starts switched off. With all of it off, the output is bit-identical to the plain measured core model (checked on all 95 test recordings, in all three quality modes).

- **OSC 2:** off / saw / pulse / triangle; octave ±2, semitones ±12, fine ±50 cents, pulse width, level, hard sync to osc 1. Goes through the same filter as osc 1.
- **ENV 2:** a second ADSR with the measured curves. Choose which envelope drives the filter (VCF ENV) and the amp (VCA ENV, when the VCA is in ENV mode).
- **LFO 2:** triangle, sine, saw up, saw down, square, sample & hold, smooth random; 0.05–50 Hz; delay; global, per voice, or per voice restarting on each note.
- **Mod matrix, 8 slots:** sources LFO 1, LFO 2, ENV 1, ENV 2, velocity, mod wheel, aftertouch, key, random-per-note → destinations pitch, osc 2 pitch, PWM, cutoff, resonance, amp, osc 2 level, LFO 2 rate. Amount is bipolar; the 0 button clears it.
- Velocity and channel aftertouch are now read from MIDI (they do nothing unless routed in the matrix).
- Four factory patches show them off: Sync Lead A, Wobble Bass A, Wide Pad A, Touch Keys A.

## Patches

The red display shows the preset number (P01–P12) or USR for your own patches, with `*` once edited. **Save…** stores the current sound. **LOAD** opens one menu with the 12 factory presets, your saved patches, "Open patch file…" and "Show patches folder". Patches are small JSON files in `~/Library/Application Support/DCO Model 6A/Patches`, storing every parameter by name, so old patches keep loading as new parameters are added (anything missing keeps its default).

## Default MIDI CC map

| CC | Control | CC | Control |
|---|---|---|---|
| 1 | Mod wheel (vibrato) | 64 | Sustain pedal |
| 7 | Volume | 71 | VCF resonance |
| 72 | Env release | 73 | Env attack |
| 74 | VCF cutoff | 75 | Env decay |
| 76 | LFO rate | 77 | DCO LFO (vibrato) |
| 78 | LFO delay | 79 | Env sustain |
| 14 | DCO range | 15 | PWM amount |
| 16 | PWM source | 17 | Pulse on/off |
| 18 | Saw on/off | 19 | Sub level |
| 20 | Noise level | 21 | HPF |
| 22 | VCF env polarity | 23 | VCF env amount |
| 24 | VCF LFO | 25 | VCF keyboard tracking |
| 26 | VCA env/gate | 27 | VCA level |
| 28 | Chorus mode | 29 | Analog amount |

Pitch bend is ±2 semitones. CC 120 / 123 stop notes. (A configurable map file comes with the Pi version.)

## Engine tests and offline demo

```
make test   # engine checks: pitch, voices, sustain, self-oscillation, extremes, MIDI, quality modes, extras
make demo   # renders demo.wav with every preset and prints a CPU benchmark
```

## What's in the sound

- DCO: band-limited saw, pulse with PWM (LFO or manual), sub-oscillator one octave down, noise.
- VCF: zero-delay-feedback 4-pole ladder with a saturating input; self-oscillates at full resonance; envelope (±), LFO and keyboard tracking.
- HPF with four positions (0 = bass boost).
- One ADSR with analog-style exponential curves; VCA in envelope or gate mode.
- LFO with delayed fade-in.
- BBD-style stereo chorus: modes I, II and I+II, with its filtering and a touch of hiss.
- "Analog" control: per-voice tuning tolerance, slow pitch drift and filter spread.
- **Voice spread (Eco and Real):** each of the six voices has the filter of one of the reference 106's six voices, as measured: cutoff about 2.5 semitones apart from brightest to darkest (with each voice's own scale error), resonance about 3 dB apart, self-oscillation level about 4.4 dB apart. At the default Analog setting (0.4) the spread is exactly as measured; 0 makes all voices identical, 1.0 is 2.5x. As on the 106, a repeated key comes back on the same voice, so a repeated note keeps its colour. Re-rendering the measurement session through the engine reproduces the hardware's per-voice cutoffs to within about 1 cent and levels to within 0.3 dB.
- 6 voices, round-robin allocation like the hardware, sustain pedal, retrigger on the same note.

## Layout

```
Sources/SynthCore/engine/   C++ engine (portable, no OS code)
Sources/SynthCore/dcoc.*    C interface + lock-free event queue to the audio thread
Sources/DCOModel6A/         Mac app (SwiftUI, AVAudioEngine, CoreMIDI)
Sources/MeasureRig/         measure-rig: SysEx measurement tool for a real Juno-106
tests/, tools/              engine tests and offline renderer
plugin/                     VST3 instrument (CMake + Steinberg VST3 SDK)
```

## measure-rig: measuring your own Juno-106

The tool that measured the reference 106 is included, so anyone with a 106 can check the model against their own instrument (or improve it). `measure-rig` drives the 106 over MIDI SysEx (it sets every slider and switch itself), plays the test notes, and records each test from your audio interface into its own 24-bit WAV, with a `manifest.json` describing exactly what was sent.

### One-time setup
1. Cables: Mac → 106 MIDI IN and 106 MIDI OUT → Mac (both directions), 106 audio outs → interface inputs 1 and 2.
2. On the 106: back-panel **Function switch on III**, MIDI channel 1 (or pass `--channel N`).
3. On the Mac: make the interface the **default input** (System Settings → Sound → Input). In Audio MIDI Setup, set it to 96 kHz if it supports it.
4. The first recording asks for microphone permission for your Terminal app. Allow it.

### Session, in order
```
swift run -c release measure-rig devices    # check the MIDI ports and audio input it sees
swift run -c release measure-rig verify     # ~5 min guided check of the SysEx layout (do this first!)
swift run -c release measure-rig recheck    # ~3 min: filter sweep + polarity switch flip trials
swift run -c release measure-rig voices     # plays C3 x12 and measures each of the six voices
swift run -c release measure-rig level      # set the interface gain (peaks -10 to -4 dBFS)
swift run -c release measure-rig run        # the full test plan: 95 recordings, ~10 minutes, hands off
swift run -c release measure-rig spread     # voice-to-voice differences: 7 recordings, ~7 minutes, needs POLY 1
swift run -c release measure-rig leftovers  # sustain curve, LFO depths, low-cutoff filter: 8 recordings, ~3 minutes
swift run -c release measure-rig patches    # optional: copy your own patches by selecting them
```
Run one part of the plan: `measure-rig run --only filter` (groups: filter, chorus, osc, env, hpf, voices, lfo). Everything is saved under `./Recordings`.

**Voice spread.** Each of the 106's six voices has its own filter and VCA chip, so they differ slightly. `spread` measures each one. Press **POLY 1** first (it can't be set over SysEx). The 106 gives a repeated key the same voice, so the rig stacks keys: it holds C3, then C3+D3, and so on up to all six keys (C3 D3 E3 F#3 G#3 A#3), adding one key at a time. Each new key has to take a voice the held keys aren't using. It then lets go of all but the last key and records that voice alone. Six steps reach six voices, and it goes round three times so the analyser can check each step got the same voice every time. The recordings cover self-oscillation at three cutoffs, noise into resonance, an open saw, a pulse wave and the envelope's sustain and release. Then analyse them (needs `pip3 install numpy scipy`):

```bash
python3 tools/analyze_spread.py Recordings/spread_<date>
```

It prints each voice's cutoff, level, pitch, resonance, pulse width, sustain level and release time as offsets from the average voice and saves `spread.json` next to the recordings. Voices are named by the key that reached them (C3 = step 1 … A#3 = step 6), not by voice board. The filter keeps settling for tens of seconds after a change, so that drift is fitted and removed before the voices are compared.

**Leftovers.** `leftovers` records the last things the model guessed rather than measured: the level at each SUSTAIN setting, how far VCF LFO moves the cutoff, how wide the LFO swings the pulse width, and two low-cutoff filter details (how fast self-oscillation starts, and resonance strength). Analyse with `python3 tools/analyze_leftovers.py Recordings/leftovers_<date>`. To compare with the engine, `tools/render_spread.py` re-renders any session folder through `render_script`.

You only touch what the tool asks you to. If `verify` reports failures, don't record yet: the `verify_...json` file holds the raw bytes your 106 sent, which is what's needed to correct the switch layout. Attach it to a GitHub issue.

**Things SysEx can't set** (the tool reminds you): bender section knobs at 0 and lever centred, Poly mode, transpose/hold off, the 106's master volume (set once, about 7, then leave it), and 20–30 minutes of warm-up.

`tools/render_script` renders a simple note-and-parameter script through the engine, for comparing the model against your recordings.

## Quality modes and performance

| Mode | Model | Internal rate | Typical 6-voice pad | Worst case |
|---|---|---|---|---|
| Basic | original (pre-measurement) | 1x | 0.97% | 0.99% |
| Eco | measured | voices 2x | 1.90% | 1.94% |
| Real (default) | measured | voices 4x, HPF + chorus 2x | 3.76% | 3.83% |

`make bench`, one core of a 2.1 GHz Xeon, 48 kHz. Basic and Eco keep the full speed of the optimized engine; Real spends the extra on anti-aliasing. Estimated on one Pi Zero 2 core (6–10x slower): Basic 6–10%, Eco 11–19%, Real 23–38% — all fit, single-threaded.

How each mode was checked:
- **Eco** nulls against the engine before optimization (residual 65–90 dB below the signal) and matches the hardware recordings (filter within ~3%, envelopes within 2%, chorus within 1%).
- **Real** matches the recordings equally well (noise, thermal noise and chorus hiss are scaled so they sound the same at 4x), and its strongest aliased partial on a C5 saw is −84 dB vs −74 dB in Eco.
- **Basic** reproduces the original engine's filter, envelopes and chorus (same spectra at fixed settings), level-matched to the other modes.

Engine optimizations (all modes): filter coefficients from a 1/128-octave table instead of `exp2` + `tan` per sample; switched-off oscillators cost nothing; separate random generators; halfband decimators use only their 12 non-zero symmetric tap pairs; power-of-two chorus buffer (mask, no integer division); envelope coefficients and measured curves cached between slider moves. The engine compiles for Cortex-A53 (`-mcpu=cortex-a53`) with no library calls in the inner voice loop.

## VST3 plugin (plugin/)

The same engine as a VST3 instrument for any DAW: 6 voices, stereo out, every parameter automatable, the same vintage panel as the Mac app (the CORE and EXTRAS pages are shown together), factory presets in the LOAD menu, and the default MIDI CC map plus mod wheel, pitch bend, aftertouch and sustain. Your DAW saves the sound with the project and in its own preset browser.

Needs Xcode (or the Command Line Tools), CMake 3.19+ and git.

```
cd plugin
./get-sdk.sh                                  # once: clones the Steinberg VST3 SDK (MIT)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The build places `DCO Model 6A.vst3` in `~/Library/Audio/Plug-Ins/VST3` and runs Steinberg's validator on it. Rescan plugins in your DAW. (Logic needs AU; that's a later step.)

## Licence

Copyright (C) 2026 Shalako.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; see `LICENSE` for details.

The VST3 SDK is © Steinberg Media Technologies GmbH under the MIT licence; it is downloaded at build time and not part of this repository. VST is a registered trademark of Steinberg Media Technologies GmbH.
