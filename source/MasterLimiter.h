// SPDX-License-Identifier: GPL-3.0-or-later
// MasterLimiter.h - the last step: nothing comes out above the ceiling, between the samples either (true peak). The user's own code, grown
// from TommyFX's limiter (source/Limiter.h there): the same look-ahead and averaged gain, with true peaks and a release that follows the music.
#pragma once

#include "TruePeak.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace master
{
/** For each sample the gain it needs is ceiling / its true peak. The gain used is the lowest needed in the next kLookAhead, rising again at
    the release, then averaged over the same look-ahead: the average of gains each at most what a sample needs is at most that, so the
    ceiling holds, and the gain falls over the look-ahead instead of at once. Short peaks are let go quickly (kFast); when it has been
    holding the level down for a while, it lets go slowly (kSlow), so a loud passage is not pumped.

    The true peaks make the sound kHalf samples late before the look-ahead; latency() is the whole. Off, the sound goes through the same
    delay untouched, so the latency never changes. */
class MasterLimiter
{
public:
    static constexpr double kLookAhead = 0.003, kFast = 0.05, kSlow = 0.5, kMemory = 1.0; // seconds

    /** Not on the audio thread: it allocates. */
    void prepare (double rate)
    {
        rate_ = rate;
        lookAhead_ = std::max (1, int (std::lround (kLookAhead * rate)));
        const auto w = size_t (lookAhead_ + 1);
        inL_.assign (w, 0);
        inR_.assign (w, 0);
        need_.assign (w, 1);
        used_.assign (w, 1);
        memory_ = std::exp (-1 / (kMemory * rate));
        clear();
    }
    void clear()
    {
        peakL_.clear();
        peakR_.clear();
        std::fill (inL_.begin(), inL_.end(), 0.0f);
        std::fill (inR_.begin(), inR_.end(), 0.0f);
        std::fill (need_.begin(), need_.end(), 1.0f);
        std::fill (used_.begin(), used_.end(), 1.0f);
        sum_ = double (used_.size());
        gain_ = 1;
        held_ = 0;
        lowest_ = 1;
        at_ = 0;
    }
    void setCeiling (double db) { ceiling_ = float (std::pow (10.0, db / 20) * 0.9995); } // a hair under, for the average's rounding
    int latency() const { return lookAhead_ + TruePeak::kHalf; }
    /** How much it has been taking, in dB, remembered over kMemory: what sets the release. */
    double held() const { return held_; }
    /** The lowest gain since the last call (1: none), for a meter. */
    float takeLowest()
    {
        const float g = lowest_;
        lowest_ = 1;
        return g;
    }

    /** on false: delayed only. */
    void process (float* l, float* r, int n, bool on)
    {
        const auto w = need_.size();
        // the release for this block, from how long it has been holding down: held_ is the reduction in dB, remembered over kMemory
        const double t = kFast + (kSlow - kFast) * std::clamp (held_ / 6.0, 0.0, 1.0);
        const float release = float (std::exp (-1 / (t * rate_)));
        for (int i = 0; i < n; ++i)
        {
            float pl = 0, pr = 0;
            const float xl = peakL_.push (l[i], pl), xr = peakR_.push (r[i], pr);
            const float peak = std::max (pl, pr);
            inL_[at_] = xl;
            inR_[at_] = xr;
            need_[at_] = on && peak > ceiling_ ? ceiling_ / peak : 1.0f;
            const float lowest = *std::min_element (need_.begin(), need_.end());
            gain_ = lowest < gain_ ? lowest : lowest + (gain_ - lowest) * release; // down at once, up at the release: never above the lowest
            sum_ += double (gain_) - used_[at_];
            used_[at_] = gain_;
            const auto oldest = (at_ + 1) % w;
            const float g = std::min (1.0f, float (sum_ / double (w)));
            lowest_ = std::min (lowest_, g);
            held_ = memory_ * held_ + (1 - memory_) * (-20 * std::log10 (std::max (g, 1e-6f)));
            l[i] = inL_[oldest] * g;
            r[i] = inR_[oldest] * g;
            at_ = oldest;
            if (at_ == 0) // the running sum drifts: count it again once a window
            {
                sum_ = 0;
                for (const float u : used_)
                    sum_ += u;
            }
        }
    }

private:
    TruePeak peakL_, peakR_;
    std::vector<float> inL_, inR_, need_, used_;
    double sum_ = 0, rate_ = 48000, held_ = 0, memory_ = 0.99;
    float gain_ = 1, lowest_ = 1, ceiling_ = 0.89f;
    int lookAhead_ = 1;
    size_t at_ = 0;
};
} // namespace master
