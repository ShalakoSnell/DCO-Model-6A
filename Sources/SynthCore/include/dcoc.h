// SPDX-License-Identifier: GPL-3.0-or-later
/* Plain C interface to the synth engine, so Swift (and anything else) can use it.
 * Threading:
 *   - dco_render() must only be called from the audio thread.
 *   - "_ui" functions may be called from ONE other thread (e.g. the main/UI thread).
 *   - "_midi" functions may be called from ONE other thread (e.g. the CoreMIDI thread).
 */
#ifndef DCOC_H
#define DCOC_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DcoEngine DcoEngine;

/* quality: 0 = Basic (original model), 1 = Eco (measured model, 2x), 2 = Real (measured model, 4x) */
DcoEngine* dco_create(double sampleRate, int voices, int quality);
void dco_destroy(DcoEngine* e);

/* Audio thread: renders n frames of stereo float. */
void dco_render(DcoEngine* e, float* left, float* right, int n);

/* Performance events from the UI thread. */
void dco_note_on_ui(DcoEngine* e, int note, int velocity);
void dco_note_off_ui(DcoEngine* e, int note);
void dco_set_param_ui(DcoEngine* e, int param, float value); /* 0..1, or index for switches */
void dco_all_notes_off_ui(DcoEngine* e);
void dco_set_quality_ui(DcoEngine* e, int quality); /* 0 = Basic, 1 = Eco, 2 = Real */

/* Raw MIDI 1.0 channel message from the MIDI thread (status, data1, data2).
   Handles note on/off, pitch bend, mod wheel, sustain, channel aftertouch and mapped CCs. */
void dco_midi(DcoEngine* e, int status, int data1, int data2);

/* Parameter metadata (static). */
int dco_param_count(void);
const char* dco_param_name(int param);
const char* dco_param_help(int param);
int dco_param_steps(int param);        /* 0 = continuous */
float dco_param_default(int param);
int dco_param_default_cc(int param);

/* Names for the mod matrix and LFO 2 menus. */
int dco_mod_source_count(void);
const char* dco_mod_source_name(int i);
int dco_mod_dest_count(void);
const char* dco_mod_dest_name(int i);
const char* dco_lfo2_shape_name(int i);

/* Factory presets: the full value of each parameter in a preset (defaults filled in). */
int dco_preset_count(void);
const char* dco_preset_name(int preset);
float dco_preset_value(int preset, int param);

/* Last values the audio thread applied (for showing MIDI CC moves in the UI). */
float dco_param_value(DcoEngine* e, int param);

/* Meters, safe from any thread. */
int dco_active_voices(DcoEngine* e);
float dco_cpu_load(DcoEngine* e);     /* 0..1: render time / buffer time, smoothed */
int dco_midi_ccs_seen(DcoEngine* e);  /* increments on every CC, for UI refresh */

#ifdef __cplusplus
}
#endif
#endif
