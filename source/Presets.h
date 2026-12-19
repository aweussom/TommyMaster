// SPDX-License-Identifier: GPL-3.0-or-later
// Presets.h - the factory presets. Their numbers are the host's program numbers and are stored by songs: never renumbered, new ones at
// the end; hosts may pick them by name, so never renamed either. A preset sets every control: what it does not name is put back to its
// default. Number 0 is the defaults, as a new copy starts.
#pragma once

#include <utility>
#include <vector>

namespace presets
{
struct Factory
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // parameter id, value in the control's own units
};

inline const std::vector<Factory>& factory()
{
    static const std::vector<Factory> list {
        { "Loud (-9)", {} }, // 0: as a new copy: as loud as most records
        { "Moderate (-11)", { { "level_target", -11 }, { "louder_db", 2 } } },
        { "Streaming (-14)", { { "level_target", -14 }, { "louder_on", 0 } } }, // where Spotify and YouTube play anyway: nothing pressed for nothing
        { "Limiter Only", { { "glue_on", 0 }, { "tape_on", 0 }, { "air_on", 0 }, { "louder_on", 0 } } }, // auto level and limiter, the sound untouched
        { "Gentle", { { "level_target", -12 }, { "glue_amount", 25 }, { "tape_drive", 30 }, { "air_amount", 50 }, { "louder_on", 0 } } },
    };
    return list;
}
} // namespace presets
