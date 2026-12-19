// SPDX-License-Identifier: GPL-3.0-or-later
// Loudness.h - loudness as ITU-R BS.1770 and EBU R128 measure it: K-weighting, then the mean square of both sides over 400 ms (momentary),
// 3 s (short-term) and the whole piece with the two gates (integrated). Our own code from the standard's published filter constants.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace master
{
/** One second-order section, direct form I, in double: x and y of the last two samples, per side. */
struct Section
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> x1 {}, x2 {}, y1 {}, y2 {};
    double run (int c, double x)
    {
        const auto i = size_t (c);
        const double y = b0 * x + b1 * x1[i] + b2 * x2[i] - a1 * y1[i] - a2 * y2[i];
        x2[i] = x1[i], x1[i] = x, y2[i] = y1[i], y1[i] = y;
        return y;
    }
    void clear() { x1 = x2 = y1 = y2 = {}; }
};

class Loudness
{
public:
    static constexpr double kSilent = -70; // LUFS: the absolute gate, and what is shown for nothing

    /** Not on the audio thread: it allocates. */
    void prepare (double rate)
    {
        // BS.1770's two stages at any rate, by the bilinear transform: a high shelf of +4 dB from about 1.7 kHz (the head), then a high pass
        // at about 38 Hz (RLB)
        {
            const double f0 = 1681.974450955533, gain = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (M_PI * f0 / rate), vh = std::pow (10.0, gain / 20), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1 + k / q + k * k;
            shelf_.b0 = (vh + vb * k / q + k * k) / a0;
            shelf_.b1 = 2 * (k * k - vh) / a0;
            shelf_.b2 = (vh - vb * k / q + k * k) / a0;
            shelf_.a1 = 2 * (k * k - 1) / a0;
            shelf_.a2 = (1 - k / q + k * k) / a0;
        }
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773, k = std::tan (M_PI * f0 / rate);
            const double a0 = 1 + k / q + k * k;
            highPass_.b0 = 1, highPass_.b1 = -2, highPass_.b2 = 1;
            highPass_.a1 = 2 * (k * k - 1) / a0;
            highPass_.a2 = (1 - k / q + k * k) / a0;
        }
        blockLength_ = std::max (1, int (std::lround (rate * 0.1)));
        bins_.assign (kBins, Bin {});
        clear();
    }
    /** Nothing measured: every reading back at silence. */
    void clear()
    {
        shelf_.clear();
        highPass_.clear();
        blocks_.fill (0);
        filled_ = 0;
        at_ = 0;
        sum_ = 0;
        count_ = 0;
        newBlock_ = false;
        resetIntegrated();
    }
    /** The integrated reading starts again (a new piece); the momentary and short-term go on. */
    void resetIntegrated()
    {
        std::fill (bins_.begin(), bins_.end(), Bin {});
        blocksCounted_ = 0;
    }

    void process (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = highPass_.run (0, shelf_.run (0, l[i])), b = highPass_.run (1, shelf_.run (1, r[i]));
            sum_ += a * a + b * b;
            if (++count_ == blockLength_)
                endBlock();
        }
    }

    /** A 100 ms block ended since the last call: the readings moved. */
    bool takeNewBlock()
    {
        const bool b = newBlock_;
        newBlock_ = false;
        return b;
    }
    /** LUFS over the last 400 ms; kSilent until there is that much. */
    double momentary() const { return filled_ < 4 ? kSilent : lufs (mean (4)); }
    /** LUFS over the last 3 s; over what there is, at least 400 ms, until then. */
    double shortTerm() const { return filled_ < 4 ? kSilent : lufs (mean (std::min (filled_, 30))); }
    /** Seconds of sound the short-term reading covers, up to 3. */
    double shortTermSeconds() const { return std::min (filled_, 30) * 0.1; }
    /** LUFS of everything since the last reset, gated as R128 says: blocks under -70 LUFS left out, then those 10 LU under the rest. */
    double integrated() const
    {
        double energy = 0;
        long count = 0;
        for (const auto& b : bins_)
            energy += b.energy, count += b.count;
        if (count == 0)
            return kSilent;
        const double gate = lufs (energy / double (count)) - 10;
        energy = 0, count = 0;
        for (size_t i = size_t (std::max (0, binOf (gate))); i < bins_.size(); ++i)
            energy += bins_[i].energy, count += bins_[i].count;
        return count == 0 ? kSilent : lufs (energy / double (count));
    }

private:
    static constexpr int kBins = 800; // 0.1 LU each, from -70 LUFS up
    struct Bin
    {
        double energy = 0;
        long count = 0;
    };
    static double lufs (double meanSquare) { return meanSquare <= 0 ? kSilent : std::max (kSilent, -0.691 + 10 * std::log10 (meanSquare)); }
    static int binOf (double l) { return std::clamp (int ((l - kSilent) * 10), 0, kBins - 1); }
    double mean (int blocks) const
    {
        double s = 0;
        for (int i = 1; i <= blocks; ++i)
            s += blocks_[size_t ((at_ + 30 - i) % 30)];
        return s / blocks;
    }
    void endBlock()
    {
        blocks_[size_t (at_)] = sum_ / blockLength_;
        at_ = (at_ + 1) % 30;
        filled_ = std::min (filled_ + 1, 1000);
        sum_ = 0;
        count_ = 0;
        newBlock_ = true;
        if (filled_ >= 4) // a 400 ms gating block every 100 ms: 75 % overlap, as R128 has it
        {
            const double m = mean (4), l = lufs (m);
            if (m > 0 && l > kSilent)
            {
                auto& b = bins_[size_t (binOf (l))];
                b.energy += m;
                ++b.count;
                ++blocksCounted_;
            }
        }
    }

    Section shelf_, highPass_;
    std::array<double, 30> blocks_ {}; // the mean square of each of the last 30 blocks of 100 ms
    std::vector<Bin> bins_;            // the gating blocks of the piece, by loudness: the integrated reading without keeping them all
    double sum_ = 0;
    int blockLength_ = 4800, count_ = 0, at_ = 0, filled_ = 0;
    long blocksCounted_ = 0;
    bool newBlock_ = false;
};
} // namespace master
