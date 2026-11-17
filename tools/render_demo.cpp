// SPDX-License-Identifier: GPL-3.0-or-later
// Renders every factory preset playing a short phrase to a WAV file, then runs a CPU benchmark.
//   ./render_demo demo.wav
#include "../Sources/SynthCore/include/dcoc.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

static constexpr double FS = 48000.0;

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    const uint32_t n = static_cast<uint32_t>(L.size()), dataBytes = n * 4, rate = 48000, byteRate = rate * 4;
    const uint16_t ch = 2, bits = 16, align = 4, pcm = 1;
    const uint32_t riff = 36 + dataBytes, fmtLen = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmtLen, 4, 1, f); std::fwrite(&pcm, 2, 1, f); std::fwrite(&ch, 2, 1, f);
    std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f); std::fwrite(&align, 2, 1, f);
    std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&dataBytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) {
        const int16_t l = static_cast<int16_t>(L[i] * 32767.0f), r = static_cast<int16_t>(R[i] * 32767.0f);
        std::fwrite(&l, 2, 1, f); std::fwrite(&r, 2, 1, f);
    }
    std::fclose(f);
}

struct Player {
    DcoEngine* e;
    std::vector<float> L, R;
    void run(double seconds) {
        const size_t n = static_cast<size_t>(seconds * FS), start = L.size();
        L.resize(start + n); R.resize(start + n);
        for (size_t i = 0; i < n; i += 128) dco_render(e, &L[start + i], &R[start + i], static_cast<int>(std::min<size_t>(128, n - i)));
    }
    void on(std::initializer_list<int> notes) { for (int n : notes) dco_midi(e, 0x90, n, 100); }
    void off(std::initializer_list<int> notes) { for (int n : notes) dco_midi(e, 0x80, n, 0); }
    void preset(int p) { for (int i = 0; i < dco_param_count(); ++i) dco_set_param_ui(e, i, dco_preset_value(p, i)); }
};

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "demo.wav";
    Player p{dco_create(FS, 6, 2), {}, {}};

    for (int pr = 0; pr < dco_preset_count(); ++pr) {
        p.preset(pr);
        const size_t startIdx = p.L.size();
        const char* name = dco_preset_name(pr);
        if (name[0] == 'D' || name[0] == 'G') {
            // Rhythmic line for bass / pluck
            const int base = name[0] == 'D' ? 36 : 60;
            const int line[] = {0, 0, 12, 0, 7, 0, 10, 12, 0, 0, 12, 0, 3, 5, 7, 10};
            for (int s = 0; s < 16; ++s) { p.on({base + line[s]}); p.run(0.12); p.off({base + line[s]}); p.run(0.07); }
            p.run(0.8);
        } else if (name[0] == 'B') {
            for (int r = 0; r < 4; ++r) { p.on({60, 64, 67, 71}); p.run(0.22); p.off({60, 64, 67, 71}); p.run(0.25); }
            p.on({58, 62, 65, 69}); p.run(1.0); p.off({58, 62, 65, 69}); p.run(1.0);
        } else if (name[0] == 'P') {
            const int mel[] = {69, 72, 76, 74, 72, 71, 72};
            const double dur[] = {0.4, 0.4, 1.2, 0.4, 0.4, 0.4, 1.6};
            for (int i = 0; i < 7; ++i) { p.on({mel[i]}); p.run(dur[i]); p.off({mel[i]}); }
            p.run(1.0);
        } else {
            // Chord progression: Am9 -> Fmaj7 -> C -> G
            p.on({45, 57, 60, 64, 67, 71}); p.run(2.2); p.off({45, 57, 60, 64, 67, 71});
            p.on({41, 57, 60, 64, 65, 69}); p.run(2.2); p.off({41, 57, 60, 64, 65, 69});
            p.on({48, 55, 60, 64, 67, 72}); p.run(2.2); p.off({48, 55, 60, 64, 67, 72});
            p.on({43, 55, 59, 62, 67, 74}); p.run(2.2); p.off({43, 55, 59, 62, 67, 74});
            p.run(2.0);
        }
        float pk = 0; for (size_t i = startIdx; i < p.L.size(); ++i) pk = std::max(pk, std::max(std::fabs(p.L[i]), std::fabs(p.R[i])));
        std::printf("%-12s peak %.3f\n", dco_preset_name(pr), pk);
    }
    float peak = 0; for (size_t i = 0; i < p.L.size(); ++i) peak = std::max(peak, std::max(std::fabs(p.L[i]), std::fabs(p.R[i])));
    writeWav(out, p.L, p.R);
    std::printf("wrote %s: %.1f s, peak %.3f\n", out, p.L.size() / FS, peak);
    dco_destroy(p.e);

    // CPU benchmark: 6 held voices, chorus on, Basic / Eco / Real
    const char* qn[] = {"Basic", "Eco ", "Real "};
    for (int q = 0; q <= 2; ++q) {
        DcoEngine* e = dco_create(FS, 6, q);
        dco_set_param_ui(e, 23 /*Chorus*/, 2);
        for (int n : {48, 55, 60, 64, 67, 71}) dco_midi(e, 0x90, n, 100);
        std::vector<float> l(128), r(128);
        const int blocks = static_cast<int>(20.0 * FS / 128);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) dco_render(e, l.data(), r.data(), 128);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("bench %s: 20 s of 6-voice audio in %.3f s -> %.1f%% of one core (%.2f%% per voice)\n",
                    qn[q], secs, 100.0 * secs / 20.0, 100.0 * secs / 20.0 / 6.0);
        dco_destroy(e);
    }
}
