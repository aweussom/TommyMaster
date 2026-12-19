// SPDX-License-Identifier: GPL-3.0-or-later
// TruePeak.h - the peaks between the samples, as a converter or a lossy encoder makes them: four times the rate by a windowed sinc
// (BS.1770 annex 2 asks for at least four), on one side. Our own code.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace master
{
class TruePeak
{
public:
    static constexpr int kTaps = 12, kHalf = kTaps / 2; // the sample a reading is about is kHalf old

    TruePeak()
    {
        for (int p = 0; p < 3; ++p) // between two samples at a quarter, a half and three quarters
        {
            const double f = (p + 1) / 4.0;
            double sum = 0;
            for (int j = 0; j < kTaps; ++j)
            {
                // sample j of the history (0 the newest) lies at -j; the point wanted lies at -(kHalf - f)
                const double t = (kHalf - f) - j, w = kaiser (t / (kHalf + 0.5));
                weights_[size_t (p)][size_t (j)] = (t == 0 ? 1.0 : std::sin (M_PI * t) / (M_PI * t)) * w;
                sum += weights_[size_t (p)][size_t (j)];
            }
            for (auto& w : weights_[size_t (p)])
                w /= sum; // nothing added to a steady level
        }
        clear();
    }
    void clear()
    {
        history_.fill (0);
        between_ = 0;
        at_ = 0;
    }
    /** Takes a sample; gives back the one kHalf samples old, and in peak the highest magnitude in the sample periods either side of it. */
    float push (float x, float& peak)
    {
        history_[size_t (at_)] = x;
        // the newest is history_[at_]; history j back is at (at_ - j)
        auto back = [this] (int j) { return history_[size_t ((at_ - j + 2 * kTaps) % kTaps)]; };
        float now = 0; // the highest between kHalf and kHalf - 1 old
        for (int p = 0; p < 3; ++p)
        {
            double s = 0;
            for (int j = 0; j < kTaps; ++j)
                s += weights_[size_t (p)][size_t (j)] * back (j);
            now = std::max (now, float (std::abs (s)));
        }
        const float centre = back (kHalf);
        peak = std::max ({ std::abs (centre), std::abs (back (kHalf - 1)), now, between_ });
        between_ = now; // for the next call this is the period before its centre
        at_ = (at_ + 1) % kTaps;
        return centre;
    }

private:
    static double kaiser (double x) // x from -1 to 1, beta 5
    {
        if (std::abs (x) >= 1)
            return 0;
        auto i0 = [] (double v) {
            double sum = 1, term = 1;
            for (int k = 1; k < 30; ++k)
            {
                term *= (v / (2 * k)) * (v / (2 * k));
                sum += term;
            }
            return sum;
        };
        return i0 (5 * std::sqrt (1 - x * x)) / i0 (5.0);
    }
    std::array<std::array<double, kTaps>, 3> weights_ {};
    std::array<float, kTaps> history_ {};
    float between_ = 0;
    int at_ = 0;
};
} // namespace master
