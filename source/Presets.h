// SPDX-License-Identifier: GPL-3.0-or-later
// Presets.h - the factory presets. Their numbers are the host's program numbers and are stored by songs: never renumbered, new ones at
// the end; hosts may pick them by name, so never renamed either. A preset sets every control: what it does not name is put back to its
// default. Number 1 is the defaults, as a new copy starts. Every one leaves the auto level off, its default (the user, 2026-12-24).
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
        { "Loud (-9)", { { "level_target", -9 } } }, // as loud as most records
        { "Moderate (-11)", {} }, // 1: as a new copy (the user, 2026-12-19: -11 sounds right; until then a new copy was Loud)
        { "Streaming (-14)", { { "level_target", -14 }, { "louder_on", 0 } } }, // where Spotify and YouTube play anyway: nothing pressed for nothing
        { "Limiter Only", { { "glue_on", 0 }, { "tape_on", 0 }, { "air_on", 0 }, { "louder_on", 0 } } }, // the limiter alone (and the auto level, once switched on), the sound untouched
        { "Gentle", { { "level_target", -12 }, { "glue_amount", 25 }, { "tape_drive", 30 }, { "air_amount", 50 }, { "louder_on", 0 } } },
    };
    return list;
}
} // namespace presets
