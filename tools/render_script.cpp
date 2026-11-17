// SPDX-License-Identifier: GPL-3.0-or-later
// Renders a simple text script through the engine, for comparing against hardware recordings.
//   render_script <script.txt> <out.wav>
// Script lines:
//   rate 48000            sample rate
//   length 3.9            seconds to render
//   param VcfFreq 0.2     set a parameter before the start (0..1 or switch index)
//   at 0.30 on 36         note on at time (s)
//   at 3.30 off 36        note off
//   at 0.80 set VcfFreq 0.05   change a parameter during the render
//   preset Velvet Pad     start from a factory preset (before any 'param' lines)
//   at 0.30 on 36 127     note on with velocity
//   at 1.00 wheel 0.8     mod wheel 0..1;   at 1.00 touch 0.5   aftertouch 0..1
#include "../Sources/SynthCore/engine/Params.h"
#include "../Sources/SynthCore/engine/Presets.h"
#include "../Sources/SynthCore/engine/Synth.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace dco;

struct Ev { double t; int kind; int a; float v; }; // kind 0 on, 1 off, 2 set, 3 wheel, 4 touch

static void writeWavFloat(const char* path, const std::vector<float>& L, const std::vector<float>& R, uint32_t rate) {
    FILE* f = std::fopen(path, "wb");
    const uint32_t n = static_cast<uint32_t>(L.size()), dataBytes = n * 8, byteRate = rate * 8, riff = 36 + dataBytes, fmtLen = 16;
    const uint16_t fmt = 3, ch = 2, bits = 32, align = 8;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmtLen, 4, 1, f); std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f);
    std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f); std::fwrite(&align, 2, 1, f);
    std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&dataBytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) { std::fwrite(&L[i], 4, 1, f); std::fwrite(&R[i], 4, 1, f); }
    std::fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: render_script script.txt out.wav [quality 0=Basic 1=Eco 2=Real]\n"); return 1; }
    std::ifstream in(argv[1]);
    double rate = 48000, length = 1;
    std::vector<std::pair<int, float>> init;
    std::vector<Ev> evs;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string w; ss >> w;
        if (w == "rate") ss >> rate;
        else if (w == "length") ss >> length;
        else if (w == "preset") {
            std::string name; std::getline(ss >> std::ws, name);
            for (const auto& pr : kPresets)
                if (name == pr.name) { for (int i = 0; i < kNumParams; ++i) init.push_back({i, kParams[i].def}); for (auto& kv : pr.values) init.push_back({static_cast<int>(kv.first), kv.second}); }
        }
        else if (w == "param") { std::string name; float v; ss >> name >> v; int p = paramFromName(name.c_str()); if (p >= 0) init.push_back({p, v}); }
        else if (w == "at") {
            double t; std::string what; ss >> t >> what;
            if (what == "on") { int n, vel = 100; ss >> n; if (!(ss >> vel)) vel = 100; evs.push_back({t, 0, n, static_cast<float>(vel)}); }
            else if (what == "wheel") { float v; ss >> v; evs.push_back({t, 3, 0, v}); }
            else if (what == "touch") { float v; ss >> v; evs.push_back({t, 4, 0, v}); }
            else if (what == "off") { int n; ss >> n; evs.push_back({t, 1, n, 0}); }
            else if (what == "set") { std::string name; float v; ss >> name >> v; evs.push_back({t, 2, paramFromName(name.c_str()), v}); }
        }
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    const int q = argc > 3 ? std::atoi(argv[3]) : 2;
    Synth s(static_cast<float>(rate), 6, static_cast<Quality>(q));
    for (auto& kv : init) s.setParam(static_cast<P>(kv.first), kv.second);
    // Let parameter smoothing settle before the recording starts.
    { std::vector<float> l(4800), r(4800); for (int i = 0; i < 20; ++i) s.render(l.data(), r.data(), 4800); }

    const size_t N = static_cast<size_t>(length * rate);
    std::vector<float> L(N), R(N);
    size_t pos = 0, e = 0;
    const size_t blk = 32;
    while (pos < N) {
        while (e < evs.size() && evs[e].t * rate <= pos) {
            const Ev& ev = evs[e++];
            if (ev.kind == 0) s.noteOn(ev.a, static_cast<int>(ev.v));
            else if (ev.kind == 3) s.modWheel(ev.v);
            else if (ev.kind == 4) s.aftertouch(ev.v);
            else if (ev.kind == 1) s.noteOff(ev.a);
            else if (ev.a >= 0) s.setParam(static_cast<P>(ev.a), ev.v);
        }
        const size_t m = std::min(blk, N - pos);
        s.render(&L[pos], &R[pos], static_cast<int>(m));
        pos += m;
    }
    writeWavFloat(argv[2], L, R, static_cast<uint32_t>(rate));
    return 0;
}
