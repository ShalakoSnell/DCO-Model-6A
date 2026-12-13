# Changelog

## Unreleased

- Engine (Eco and Real): measured voice spread. Each voice gets one of the reference 106's six measured filter chips: cutoff offset and scale error, resonance and self-oscillation level (`VoiceTrims.h`). Full size at the default Analog 0.4. Basic is unchanged (bit-identical).
- Engine (Eco and Real): a repeated key goes back to the free voice that last played it, as measured on the 106, so a repeated note keeps its voice's colour.
- Engine (Eco and Real): slow random cutoff drift reduced to match the hardware (one voice wandered under 3 cents over two minutes).
- measure-rig: new `leftovers` command (~3 min): sustain curve, VCF LFO depth, LFO PWM depth, self-oscillation start-up and resonance at low cutoff. `tools/analyze_leftovers.py` reads it.
- `tools/render_spread.py`: re-renders a measure-rig session (including slider moves) through the engine so `analyze_spread.py` can compare engine and hardware.
- measure-rig: new `spread` command records each of the six voices separately (POLY 1, 7 recordings, ~7 min): stack keys 1, 1+2 … 1–6, let go of all but the last key, record that voice alone (Shalako's method). The first version repeated C3, which the 106 always plays on the same voice.
- `tools/analyze_spread.py`: per-voice cutoff, level, pitch, resonance, pulse width and envelope offsets, with the filter's settling drift removed, saved as `spread.json`.

## 0.1.0 — 2026-11-17 (first public release)

- Sound engine modelled on measurements of a real Roland Juno-106 (95 recordings): filter, resonance, envelopes, oscillators, HPF, chorus, LFO.
- Engine modes: Basic (pre-measurement model), Eco (measured, 2x oversampled), Real (measured, 4x; default).
- Extras, all off by default: osc 2 with hard sync, ENV 2, LFO 2, 8-slot mod matrix, velocity and aftertouch.
- Mac app (SwiftUI) with playable keyboard, MIDI input, patch save/load, 12 factory presets.
- VST3 instrument with the same vintage panel, UI sizes 85–200%, tested in Cubase on Apple Silicon.
- `measure-rig`: SysEx measurement tool for checking the model against your own Juno-106.

Known gaps: voice-to-voice spread not yet measured; no AU version yet; Raspberry Pi version not started.
