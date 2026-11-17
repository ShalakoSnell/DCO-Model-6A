// SPDX-License-Identifier: GPL-3.0-or-later
// MIDI CC -> parameter map, loaded from a simple text file.
#pragma once
#include "Params.h"
#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace dco {

class CcMap {
public:
    CcMap() { reset(); }

    void reset() {
        map_.fill(-1);
        for (int i = 0; i < kNumParams; ++i)
            if (kParams[i].defaultCc >= 0) map_[kParams[i].defaultCc] = i;
    }

    // File format, one per line:  <ParamName> <cc>   ('#' starts a comment).
    // Lines replace the default CC for that parameter. Returns false if the file can't be opened.
    bool load(const std::string& path, std::string& report) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        int lineNo = 0;
        while (std::getline(f, line)) {
            ++lineNo;
            const auto hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            std::istringstream ss(line);
            std::string name; int cc;
            if (!(ss >> name)) continue;
            if (!(ss >> cc) || cc < 0 || cc > 127) { report += "line " + std::to_string(lineNo) + ": bad CC\n"; continue; }
            const int p = paramFromName(name.c_str());
            if (p < 0) { report += "line " + std::to_string(lineNo) + ": unknown parameter '" + name + "'\n"; continue; }
            for (auto& m : map_) if (m == p) m = -1;  // remove old binding
            map_[cc] = p;
        }
        return true;
    }

    int paramForCc(int cc) const { return (cc >= 0 && cc < 128) ? map_[cc] : -1; }

    void print(FILE* out) const {
        for (int cc = 0; cc < 128; ++cc)
            if (map_[cc] >= 0) std::fprintf(out, "  CC %3d -> %-11s %s\n", cc, kParams[map_[cc]].name, kParams[map_[cc]].help);
    }

private:
    std::array<int, 128> map_;
};

} // namespace dco
