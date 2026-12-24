// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <random>
#include <set>

using Catch::Approx;

namespace
{
constexpr double kPi = 3.14159265358979, kRate = 48000;

void set (PluginProcessor& p, const char* id, float v)
{
    auto* q = p.state.getParameter (id);
    q->setValueNotifyingHost (q->convertTo0to1 (v));
}
float meter (PluginProcessor& p, const char* id)
{
    auto* q = p.state.getParameter (id);
    return q->convertFrom0to1 (q->getValue());
}
struct Out
{
    std::vector<float> l, r;
    double load = 0;
};
template <class Source>
Out run (PluginProcessor& p, double seconds, Source source, int block = 256)
{
    Out o;
    juce::AudioBuffer<float> b (2, block);
    const int n = int (seconds * kRate) / block * block;
    const auto t0 = juce::Time::getHighResolutionTicks();
    for (int at = 0; at < n; at += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto [x, y] = source (at + i);
            b.setSample (0, i, x);
            b.setSample (1, i, y);
        }
        juce::MidiBuffer none;
        p.processBlock (b, none);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + block);
        o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + block);
    }
    o.load = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / (n / kRate);
    return o;
}
/** A band: bass, chords, hats and a kick, at a level in dB. Loud and quiet bars, like a song. */
auto band (double db, unsigned seed = 7)
{
    auto noise = std::make_shared<std::minstd_rand> (seed);
    const double g = std::pow (10.0, db / 20);
    return [=] (int i) {
        const double t = i / kRate, beat = std::fmod (t * 2, 1.0); // 120 bpm
        double x = 0;
        x += 0.5 * std::sin (2 * kPi * 55 * t) * (0.7 + 0.3 * std::sin (2 * kPi * 0.5 * t));                       // bass
        for (const double f : { 220.0, 277.18, 329.63, 440.0 })
            x += 0.08 * std::sin (2 * kPi * f * t);                                                                 // chord
        x += 0.9 * std::exp (-beat * 25) * std::sin (2 * kPi * 60 * beat);                                         // kick
        x += 0.15 * std::exp (-std::fmod (t * 4, 1.0) * 40) * (double ((*noise)()) / double (std::minstd_rand::max()) - 0.5); // hats
        const double section = std::fmod (t, 16) < 8 ? 0.6 : 1.0;                                                     // verse, chorus
        const float y = float (g * x * section);
        return std::pair { y, 0.95f * y };
    };
}
auto silence()
{
    return [] (int) { return std::pair { 0.0f, 0.0f }; };
}
/** The loudness of what came out, measured afresh: from `from` seconds to the end. */
double lufs (const Out& o, double from)
{
    master::Loudness m;
    m.prepare (kRate);
    const auto a = size_t (from * kRate);
    m.process (o.l.data() + a, o.r.data() + a, int (o.l.size() - a));
    return m.integrated();
}
/** The highest true peak, by eight times the rate (a finer look than the plug-in's own four). */
double truePeakDb (const Out& o, size_t from = 0)
{
    double top = 0;
    for (const auto* c : { &o.l, &o.r })
        for (size_t i = from + 8; i + 8 < c->size(); ++i)
            for (int k = 0; k < 8; ++k)
            {
                const double f = k / 8.0;
                double s = 0;
                for (int j = -8; j <= 8; ++j)
                {
                    const double t = j - f, w = 0.5 + 0.5 * std::cos (kPi * t / 9);
                    s += (*c)[i + size_t (j)] * (t == 0 ? 1.0 : std::sin (kPi * t) / (kPi * t)) * w;
                }
                top = std::max (top, std::abs (s));
            }
    return 20 * std::log10 (top + 1e-30);
}
} // namespace

TEST_CASE ("Loudness as BS.1770 measures it")
{
    master::Loudness m;
    m.prepare (kRate);
    std::vector<float> l (size_t (kRate * 5)), r (l.size());
    SECTION ("a 997 Hz sine at full scale on both sides: 0 LUFS; on one side: -3 LUFS")
    {
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = float (std::sin (2 * kPi * 997 * double (i) / kRate));
        m.process (l.data(), r.data(), int (l.size()));
        CHECK (m.momentary() == Approx (0.0).margin (0.1));
        CHECK (m.shortTerm() == Approx (0.0).margin (0.1));
        CHECK (m.integrated() == Approx (0.0).margin (0.1));
        m.clear();
        std::fill (r.begin(), r.end(), 0.0f);
        m.process (l.data(), r.data(), int (l.size()));
        CHECK (m.integrated() == Approx (-3.01).margin (0.1));
    }
    SECTION ("silence is left out of the integrated reading, and so is what lies 10 LU under the rest")
    {
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = float (0.1 * std::sin (2 * kPi * 997 * double (i) / kRate)); // -20 LUFS
        m.process (l.data(), r.data(), int (l.size()));
        std::vector<float> quiet (l.size());
        for (size_t i = 0; i < l.size(); ++i)
            quiet[i] = 0.001f * l[i] / 0.1f; // -60 LUFS: under the relative gate
        m.process (quiet.data(), quiet.data(), int (quiet.size()));
        std::vector<float> zero (l.size());
        m.process (zero.data(), zero.data(), int (zero.size()));
        CHECK (m.integrated() == Approx (-20.0).margin (0.2)); // the blocks across the step down still count
        CHECK (m.momentary() == master::Loudness::kSilent);
    }
}

TEST_CASE ("True peaks: between the samples")
{
    // a sine at a quarter of the rate, 45 degrees on: every sample at 0.707, the wave itself reaching 1
    master::TruePeak t;
    float top = 0, sampleTop = 0;
    for (int i = 0; i < 1000; ++i)
    {
        const float x = float (std::sin (kPi / 2 * i + kPi / 4));
        float peak = 0;
        t.push (x, peak);
        if (i > 50)
            top = std::max (top, peak), sampleTop = std::max (sampleTop, std::abs (x));
    }
    CHECK (sampleTop == Approx (0.7071).margin (0.001));
    CHECK (20 * std::log10 (top) == Approx (0.0).margin (0.3));
}

TEST_CASE ("The master: as loud as the target, never above the ceiling, whatever comes in")
{
    for (const double in : { -24.0, -12.0, 0.0 })
    {
        PluginProcessor p;
        set (p, ids::levelOn, 1); // off by default
        p.prepareToPlay (kRate, 256);
        const auto o = run (p, 60, band (in));
        const double out = lufs (o, 40), tp = truePeakDb (o, size_t (40 * kRate));
        INFO ("in " << in << " dB: out " << out << " LUFS, true peak " << tp << " dBTP, auto level " << meter (p, ids::levelGain) << " dB, limiter "
                    << meter (p, ids::limitReduction) << " dB");
        CHECK (std::abs (out - -11.0) < 1.0);
        CHECK (tp <= -1.0 + 0.1);
        CHECK (meter (p, ids::meterShort) == Approx (out).margin (1.5));
    }
}

TEST_CASE ("Off, the limiter only delays; on, its ceiling holds for samples and between them")
{
    for (const double ceiling : { -1.0, -3.0, 0.0 })
    {
        PluginProcessor p;
        set (p, ids::levelOn, 0);
        for (const auto* id : { ids::glueOn, ids::tapeOn, ids::airOn, ids::louderOn })
            set (p, id, 0);
        set (p, ids::input, 12);
        set (p, ids::limitCeiling, float (ceiling));
        p.prepareToPlay (kRate, 256);
        const auto o = run (p, 10, band (-6));
        INFO ("ceiling " << ceiling);
        CHECK (truePeakDb (o, size_t (kRate)) <= ceiling + 0.1);
    }
    PluginProcessor p;
    set (p, ids::levelOn, 0);
    for (const auto* id : { ids::glueOn, ids::tapeOn, ids::airOn, ids::louderOn, ids::limitOn })
        set (p, id, 0);
    p.prepareToPlay (kRate, 256);
    const int late = p.getLatencySamples();
    CHECK (late == int (std::lround (master::MasterLimiter::kLookAhead * kRate)) + master::TruePeak::kHalf);
    std::vector<std::pair<float, float>> in;
    auto b = band (-20);
    const auto o = run (p, 2, [&] (int i) {
        in.push_back (b (i));
        return in.back();
    });
    size_t differ = 0;
    for (size_t i = size_t (late); i < o.l.size(); ++i)
        differ += (o.l[i] != in[i - size_t (late)].first) + (o.r[i] != in[i - size_t (late)].second);
    CHECK (differ == 0);
}

TEST_CASE ("The auto level holds still in a pause, and comes back to the music without a jump")
{
    PluginProcessor p;
    set (p, ids::levelOn, 1); // off by default
    p.prepareToPlay (kRate, 256);
    run (p, 40, band (-24));
    const float before = meter (p, ids::levelGain);
    CHECK (before > 10); // it raised a quiet band
    const auto pause = run (p, 10, silence());
    CHECK (meter (p, ids::levelGain) == Approx (before).margin (0.3));
    float tail = 0;
    for (size_t i = size_t (kRate); i < pause.l.size(); ++i)
        tail = std::max (tail, std::abs (pause.l[i]));
    CHECK (tail < 1e-4f); // nothing made of nothing
}

TEST_CASE ("The auto level alone does not ride the music: quiet parts stay quiet, loud stay loud")
{
    // the user's report (2026-12-19): everything off but the auto level, and the volume pumped. A song's own ups and downs (8 s verse and
    // chorus 4.4 dB apart; 2 s phrases 10 dB apart) are the music: the gain should hold still through them once it has found the song
    struct Case { const char* name; double phrase, quiet; };
    for (const auto c : { Case { "verse and chorus", 0, 1 }, Case { "2 s phrases, 10 dB apart", 2, 0.316 } })
    {
        PluginProcessor p;
        set (p, ids::levelOn, 1); // off by default
        for (const auto* id : { ids::glueOn, ids::tapeOn, ids::airOn, ids::louderOn, ids::limitOn })
            set (p, id, 0);
        p.prepareToPlay (kRate, 256);
        auto b = band (-14);
        auto source = [&] (int i) {
            auto [x, y] = b (i);
            const double g = c.phrase > 0 && std::fmod (i / kRate, 2 * c.phrase) >= c.phrase ? c.quiet : 1.0;
            return std::pair { float (x * g), float (y * g) };
        };
        int clock = 0;
        auto timed = [&] (int) { return source (clock++); };
        run (p, 40, timed);
        float low = 1e9f, high = -1e9f;
        for (int i = 0; i < 320; ++i) // 32 s, read every 100 ms
        {
            run (p, 0.1, timed, 160);
            low = std::min (low, meter (p, ids::levelGain));
            high = std::max (high, meter (p, ids::levelGain));
        }
        INFO (c.name << ": the gain went from " << low << " to " << high << " dB");
        CHECK (high - low < 1.5f);
    }
}

TEST_CASE ("A loud band after a quiet piece and a quiet intro comes in near the target, not pinned to the limiter")
{
    // in a host that keeps the plug-in between songs: a quiet piece leaves the auto level well up (it holds in pauses, by design), the
    // next song opens near silence and then the whole band comes in. Before the fix the band came in about 10 dB over the target and stayed
    // on the limiter for seconds while the gain came down at 2 dB a second. From half a second after the band comes in, at most 3 LU over
    for (const double before : { -30.0, -26.0, -23.0 }) // the piece before: 14, 10 and 7 dB under the band
    {
    PluginProcessor p;
    set (p, ids::levelOn, 1); // off by default
    p.prepareToPlay (kRate, 480);
    const double target = meter (p, ids::levelTarget);
    run (p, 40, band (before, 9), 480);     // the quiet piece before
    CHECK (meter (p, ids::levelGain) > 4);  // it raised it
    run (p, 5, silence(), 480);             // between the songs
    auto intro = band (-54, 3), full = band (-16, 5);
    int clock = 0;
    const int startsAt = int (3 * kRate);
    const auto o = run (p, 9, [&] (int) { const int i = clock++; return i < startsAt ? intro (i) : full (i - startsAt); }, 480);
    for (double from = 3.5; from + 1 <= 9; from += 0.5)
    {
        master::Loudness m;
        m.prepare (kRate);
        const auto a = size_t (from * kRate);
        m.process (o.l.data() + a, o.r.data() + a, int (kRate));
        INFO ("piece before at " << before << " dB, at " << from << " s: out " << m.momentary() << " LUFS, target " << target);
        // 7 dB under is near what a song's own loud and quiet parts can be: there it does not relearn, and the gain comes down at its
        // usual 2 dB a second, from at most some 4 LU over
        CHECK (m.momentary() < target + (before > -24 ? 4.5 : 3));
    }
    }
}

TEST_CASE ("Off through a quiet intro and on as the band comes in: the band comes in at the target, whatever the piece before left")
{
    // a host that knows its song switches the auto level off before the piece and on as the band comes in. Off, the gain goes back to
    // as it came (at once at the piece's start); on, it learns the band afresh and does not carry the quiet intro's or the last piece's gain
    for (const bool transport : { true, false }) // a start of play, or none (an offline render that keeps the plug-in): silence between
    {
        PluginProcessor p;
        set (p, ids::levelOn, 1); // off by default
        p.prepareToPlay (kRate, 480);
        const double target = meter (p, ids::levelTarget);
        run (p, 40, band (-30, 9), 480); // a quiet piece: the gain well up
        CHECK (meter (p, ids::levelGain) > 10);
        set (p, ids::levelOn, 0);
        run (p, 1, silence(), 480);
        if (transport)
            p.resetIntegrated();
        auto intro = band (-54, 3), full = band (-16, 5);
        int clock = 0;
        const int startsAt = int (3 * kRate);
        Out o;
        auto source = [&] (int) { const int i = clock++; return i < startsAt ? intro (i) : full (i - startsAt); };
        auto add = [&] (const Out& part) { o.l.insert (o.l.end(), part.l.begin(), part.l.end()), o.r.insert (o.r.end(), part.r.begin(), part.r.end()); };
        add (run (p, 3, source, 480));
        CHECK (std::abs (meter (p, ids::levelGain)) < 0.3f); // the intro as it came
        set (p, ids::levelOn, 1);
        add (run (p, 9, source, 480));
        // the band's verse runs to 11 s here (its chorus, 4.4 dB up, is the music, not the gain): from the band's first second, at most 2 LU over
        for (double from = 3.0; from + 1 <= 11; from += 0.5)
        {
            master::Loudness m;
            m.prepare (kRate);
            const auto a = size_t (from * kRate);
            m.process (o.l.data() + a, o.r.data() + a, int (kRate));
            INFO ((transport ? "a start of play" : "no start of play") << ", at " << from << " s: out " << m.momentary() << " LUFS, target " << target);
            CHECK (m.momentary() < target + 2);
        }
        // and it found the band: the gain within 1.5 dB of what a copy that heard only the band settles on
        PluginProcessor only;
        set (only, ids::levelOn, 1); // off by default
        only.prepareToPlay (kRate, 480);
        run (only, 9, band (-16, 5), 480);
        INFO ("gain " << meter (p, ids::levelGain) << " dB, the band alone " << meter (only, ids::levelGain) << " dB");
        CHECK (std::abs (meter (p, ids::levelGain) - meter (only, ids::levelGain)) < 1.5f);
    }
}

TEST_CASE ("The meters are read-only, never saved, and switched sections never click")
{
    PluginProcessor p;
    for (const auto* id : ids::meters)
    {
        auto* q = p.state.getParameter (id);
        REQUIRE (q != nullptr);
        CHECK_FALSE (q->isAutomatable());
        CHECK ((((unsigned) q->getCategory() & 0xffff0000) >> 16) == 2); // a meter: VST3 read-only
    }
    p.prepareToPlay (kRate, 256);
    run (p, 5, band (-12));
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), int (saved.getSize())); // a header, then the text
    REQUIRE (xml != nullptr);
    const auto text = xml->toString();
    for (const auto* id : ids::meters)
        CHECK_FALSE (text.contains (id));
    CHECK (text.contains (ids::levelTarget));

    // every section switched off and on while a steady tone plays: no step bigger than the tone's own
    PluginProcessor q;
    set (q, ids::levelOn, 0);
    q.prepareToPlay (kRate, 256);
    auto clock = std::make_shared<int> (0); // one tone across the calls: run() counts from 0 each time
    auto tone = [clock] (int) { const float x = 0.1f * float (std::sin (2 * kPi * 220 * (*clock)++ / kRate)); return std::pair { x, x }; };
    run (q, 2, tone);
    float jump = 0;
    for (const auto* id : { ids::peqOn, ids::glueOn, ids::tapeOn, ids::airOn, ids::louderOn, ids::limitOn })
        for (const float v : { 0.0f, 1.0f, 0.0f, 1.0f })
        {
            set (q, id, v);
            const auto o = run (q, 0.2, tone);
            for (size_t i = 1; i < o.l.size(); ++i)
                jump = std::max (jump, std::abs (o.l[i] - o.l[i - 1]));
        }
    CHECK (jump < 0.1f); // the tone moves at most 0.1 * 2 pi * 220 / 48000 = 0.003 a sample; saturation adds some, a click far more
}

TEST_CASE ("The parametric EQ: off in every preset; on, a bell raises its own frequency and leaves the rest; the low cut takes the low end")
{
    PluginProcessor p;
    for (int i = 0; i < p.getNumPrograms(); ++i)
    {
        p.chooseFactory (i);
        CHECK (meter (p, ids::peqOn) == 0);
    }
    auto level = [] (double hz, bool peq, float lowCut = 20) {
        PluginProcessor q;
        for (const auto* id : { ids::levelOn, ids::glueOn, ids::tapeOn, ids::airOn, ids::louderOn, ids::limitOn })
            set (q, id, 0);
        set (q, ids::peqOn, peq ? 1.0f : 0.0f);
        set (q, ids::peq2Hz, 1000);
        set (q, ids::peq2Db, 6);
        set (q, ids::peq2Q, 1);
        set (q, ids::peqLowCut, lowCut);
        q.prepareToPlay (kRate, 256);
        const auto o = run (q, 1, [hz] (int i) { const float x = 0.1f * float (std::sin (2 * kPi * hz * i / kRate)); return std::pair { x, x }; });
        double sum = 0;
        for (size_t i = o.l.size() / 2; i < o.l.size(); ++i)
            sum += double (o.l[i]) * o.l[i];
        return 10 * std::log10 (sum / double (o.l.size() / 2));
    };
    CHECK (level (1000, true) - level (1000, false) == Approx (6).margin (0.1));
    CHECK (level (100, true) - level (100, false) == Approx (0).margin (0.2));
    CHECK (level (10000, true) - level (10000, false) == Approx (0).margin (0.2));
    CHECK (level (50, true, 200) - level (50, true) < -20);                         // two octaves under, 12 dB an octave
    CHECK (level (2000, true, 200) - level (2000, true) == Approx (0).margin (0.1)); // far above: untouched
}

TEST_CASE ("Load", "[.cpu]")
{
    PluginProcessor p;
    set (p, ids::levelOn, 1); // off by default
    p.prepareToPlay (kRate, 256);
    const auto o = run (p, 20, band (-12));
    WARN ("all on: " << 100 * o.load << " % of one core");
}

namespace
{
juce::String parameterTable()
{
    PluginProcessor p;
    juce::String out = "id\tname\tmin\tmax\tdefault\tunit or values\tlongest tail s\tread-only\n";
    for (auto* parameter : p.getParameters())
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        REQUIRE (q != nullptr);
        const auto range = q->getNormalisableRange();
        juce::String values = q->getLabel();
        if (dynamic_cast<juce::AudioParameterBool*> (q) != nullptr)
            values = "off | on";
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (q))
            values = choice->choices.joinIntoString (" | ");
        const bool isMeter = std::find_if (ids::meters.begin(), ids::meters.end(), [&] (const char* m) { return q->getParameterID() == m; }) != ids::meters.end();
        out << q->getParameterID() << "\t" << q->getName (100) << "\t" << range.start << "\t" << range.end << "\t" << q->convertFrom0to1 (q->getDefaultValue())
            << "\t" << values << "\t\t" << (isMeter ? "meter" : "") << "\n";
    }
    return out;
}
juce::File docsTable() { return juce::File (__FILE__).getParentDirectory().getSiblingFile ("docs").getChildFile ("TommyMaster-parameters.tsv"); }
} // namespace

TEST_CASE ("The parameter table shipped in the bundle is the plug-in's own", "[params]")
{
    // ids and display names are stored by songs and used by the host: they never change, new ones come last
    REQUIRE (docsTable().existsAsFile());
    CHECK (docsTable().loadFileAsString().replace ("\r\n", "\n") == parameterTable());
}

juce::String presetTable()
{
    juce::String out = "program\tname\tvalues (id=value; every other control at its default)\n";
    for (size_t i = 0; i < presets::factory().size(); ++i)
    {
        const auto& f = presets::factory()[i];
        juce::StringArray values;
        for (const auto& [id, v] : f.values)
            values.add (juce::String (id) + "=" + juce::String (v));
        out << int (i) << "\t" << f.name << "\t" << values.joinIntoString ("; ") << "\n";
    }
    return out;
}

juce::File docsPresets() { return docsTable().getSiblingFile ("TommyMaster-presets.tsv"); }

TEST_CASE ("The parameter list", "[.params]")
{
    CHECK (docsTable().replaceWithText (parameterTable()));
    CHECK (docsPresets().replaceWithText (presetTable()));
}

TEST_CASE ("The preset table shipped in the bundle is the plug-in's own", "[params]")
{
    // program numbers and names are stored by songs and picked by hosts: never renumbered or renamed, new ones come last
    REQUIRE (docsPresets().existsAsFile());
    CHECK (docsPresets().loadFileAsString().replace ("\r\n", "\n") == presetTable());
}

TEST_CASE ("Every factory preset names real controls, in range, and sets every control; number 1 is a new copy; the program is saved")
{
    PluginProcessor p;
    p.prepareToPlay (kRate, 256);
    CHECK (p.getCurrentProgram() == 1);
    CHECK (presets::factory()[1].values.empty());
    CHECK (meter (p, ids::levelTarget) == Approx (-11));
    std::set<juce::String> names;
    for (int i = p.getNumPrograms() - 1; i >= 0; --i) // backwards, every one after others changed things
    {
        const auto& f = presets::factory()[size_t (i)];
        INFO (f.name);
        CHECK (names.insert (f.name).second);
        CHECK (p.getProgramName (i) == juce::String (f.name));
        for (const auto& [id, v] : f.values)
        {
            auto* q = dynamic_cast<juce::RangedAudioParameter*> (p.state.getParameter (id));
            REQUIRE (q != nullptr);
            CHECK (v >= q->getNormalisableRange().start);
            CHECK (v <= q->getNormalisableRange().end);
        }
        p.setCurrentProgram (i);
        CHECK (p.getCurrentProgram() == i);
        for (const auto* id : ids::all)
        {
            auto* q = dynamic_cast<juce::RangedAudioParameter*> (p.state.getParameter (id));
            float want = q->convertFrom0to1 (q->getDefaultValue());
            for (const auto& [named, v] : f.values)
                if (juce::String (named) == id)
                    want = v;
            INFO (id);
            CHECK (q->convertFrom0to1 (q->getValue()) == Approx (want).margin (1e-3));
        }
    }
    p.setCurrentProgram (2);
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    PluginProcessor q;
    q.setStateInformation (saved.getData(), int (saved.getSize()));
    CHECK (q.getCurrentProgram() == 2);
    CHECK (meter (q, ids::levelTarget) == Approx (-14));
}


TEST_CASE ("A picture of the panel", "[.snapshot]")
{
    PluginProcessor p;
    set (p, ids::levelOn, 1); // off by default
    p.prepareToPlay (kRate, 256);
    run (p, 20, band (-18));
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 1.5f);
    juce::FileOutputStream f (juce::File (juce::SystemStats::getEnvironmentVariable ("TOMMY_OUT", ".")).getChildFile ("TommyMaster.png"));
    f.setPosition (0);
    f.truncate();
    CHECK (juce::PNGImageFormat().writeImageToStream (image, f));
    // and with the parametric EQ on: its view, its curve
    e.reset();
    set (p, ids::peqOn, 1);
    set (p, ids::peqLowCut, 40);
    set (p, ids::peq1Db, 3);
    set (p, ids::peq2Hz, 250);
    set (p, ids::peq2Db, -4);
    set (p, ids::peq3Db, 2);
    set (p, ids::peq4Type, 1);
    set (p, ids::peq4Db, -3);
    std::unique_ptr<juce::AudioProcessorEditor> peq (p.createEditor());
    juce::FileOutputStream f2 (juce::File (juce::SystemStats::getEnvironmentVariable ("TOMMY_OUT", ".")).getChildFile ("TommyMaster-peq.png"));
    f2.setPosition (0);
    f2.truncate();
    CHECK (juce::PNGImageFormat().writeImageToStream (peq->createComponentSnapshot (peq->getLocalBounds(), true, 1.5f), f2));
}

// a WAV through the plug-in, for listening: MASTER_IN, MASTER_OUT (24-bit WAV), MASTER_SET "id=value id=value" in the parameters' own
// units. The sound comes out as late as the plug-in tells a host; that much is cut from the start, so the two line up. MASTER_SETTLE=1: the
// file goes through once first, unheard, so the auto level has found its gain (as some seconds into a song).
TEST_CASE ("A file through the master", "[.file]")
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (juce::File (juce::SystemStats::getEnvironmentVariable ("MASTER_IN", {}))));
    REQUIRE (in != nullptr);
    PluginProcessor p;
    for (const auto& pair : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("MASTER_SET", {}), " ", {}))
    {
        const auto id = pair.upToFirstOccurrenceOf ("=", false, false);
        REQUIRE (p.state.getParameter (id) != nullptr);
        set (p, id.toRawUTF8(), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    }
    p.prepareToPlay (in->sampleRate, 256);
    const int late = p.getLatencySamples(), length = int (in->lengthInSamples);
    juce::AudioBuffer<float> b (2, length + late);
    const bool settle = juce::SystemStats::getEnvironmentVariable ("MASTER_SETTLE", "0") == "1";
    for (int pass = settle ? 0 : 1; pass < 2; ++pass)
    {
        b.clear();
        in->read (&b, 0, length, 0, true, true);
        for (int at = 0; at < b.getNumSamples(); at += 256)
        {
            juce::AudioBuffer<float> part (b.getArrayOfWritePointers(), 2, at, juce::jmin (256, b.getNumSamples() - at));
            juce::MidiBuffer none;
            p.processBlock (part, none);
        }
    }
    juce::File file (juce::SystemStats::getEnvironmentVariable ("MASTER_OUT", {}));
    file.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> out (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (file), in->sampleRate, 2, 24, {}, 0));
    REQUIRE (out != nullptr);
    CHECK (out->writeFromAudioSampleBuffer (b, late, length));
    const auto r = p.reading();
    WARN ("integrated " << r.integrated << " LUFS, auto level " << r.gain << " dB at the end");
}
