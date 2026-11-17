// Plugin state: every parameter saved by name, so projects survive new parameters being added.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include <functional>
#include <string>

namespace dco6a {

constexpr Steinberg::int32 kStateVersion = 1;

// Writes: version, count, then (name, normalized value) pairs.
inline bool writeState(Steinberg::IBStream* stream, Steinberg::int32 count,
                       const std::function<const char*(Steinberg::int32)>& nameAt,
                       const std::function<double(Steinberg::int32)>& valueAt) {
    Steinberg::IBStreamer s(stream); // native byte order (little-endian on every Mac)
    if (!s.writeInt32(kStateVersion) || !s.writeInt32(count)) return false;
    for (Steinberg::int32 i = 0; i < count; ++i) {
        if (!s.writeStr8(nameAt(i)) || !s.writeDouble(valueAt(i))) return false;
    }
    return true;
}

// Reads what writeState wrote and calls apply(name, value) for each entry.
inline bool readState(Steinberg::IBStream* stream,
                      const std::function<void(const std::string&, double)>& apply) {
    Steinberg::IBStreamer s(stream); // native byte order (little-endian on every Mac)
    Steinberg::int32 version = 0, count = 0;
    if (!s.readInt32(version) || version < 1 || !s.readInt32(count) || count < 0 || count > 4096) return false;
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::char8* name = s.readStr8();
        double value = 0.0;
        const bool ok = name != nullptr && s.readDouble(value);
        if (ok) apply(std::string(name), value);
        delete[] name;
        if (!ok) return false;
    }
    return true;
}

} // namespace dco6a
