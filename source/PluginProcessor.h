// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Presets.h"
#include "Airwindows.h"
#include "Eq.h"
#include "ParamEq.h"
#include "Loudness.h"
#include "MasterLimiter.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace ids
{
// saved in projects: never renamed, new ones at the end. A section is the id up to the first underscore, its switch <section>_on.
inline constexpr const char *levelOn = "level_on", *levelTarget = "level_target", *input = "input",
                            // the parametric EQ, as TommyFX's (the same ids and names) plus a low cut; it replaced the three-band EQ (2026-12-22)
                            *peqOn = "peq_on", *peqLowCut = "peq_low_cut", *peq1Type = "peq_1_type", *peq1Hz = "peq_1_hz", *peq1Db = "peq_1_db",
                            *peq1Q = "peq_1_q", *peq2Hz = "peq_2_hz", *peq2Db = "peq_2_db", *peq2Q = "peq_2_q", *peq3Hz = "peq_3_hz",
                            *peq3Db = "peq_3_db", *peq3Q = "peq_3_q", *peq4Type = "peq_4_type", *peq4Hz = "peq_4_hz", *peq4Db = "peq_4_db",
                            *peq4Q = "peq_4_q",
                            *glueOn = "glue_on", *glueAmount = "glue_amount", *tapeOn = "tape_on", *tapeDrive = "tape_drive",
                            *airOn = "air_on", *airAmount = "air_amount", *louderOn = "louder_on", *louderDb = "louder_db",
                            *limitOn = "limit_on", *limitCeiling = "limit_ceiling";
inline constexpr std::array all { levelOn, levelTarget, input,
    peqOn, peqLowCut, peq1Type, peq1Hz, peq1Db, peq1Q, peq2Hz, peq2Db, peq2Q, peq3Hz, peq3Db, peq3Q, peq4Type, peq4Hz, peq4Db, peq4Q,
    glueOn, glueAmount, tapeOn, tapeDrive, airOn, airAmount, louderOn, louderDb, limitOn, limitCeiling };
/** Meters, not controls and not in `all`: the plug-in sets them as it plays, read-only for the host, never saved. After the controls. */
inline constexpr const char *limitReduction = "limit_reduction", *levelGain = "level_gain", *meterMomentary = "meter_momentary",
                            *meterShort = "meter_short", *meterIntegrated = "meter_integrated", *meterTruePeak = "meter_true_peak";
inline constexpr std::array meters { limitReduction, levelGain, meterMomentary, meterShort, meterIntegrated, meterTruePeak };
} // namespace ids

class PluginProcessor final : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay (double rate, int block) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    /** The host's bypass: the sound goes through as it came. Every section starts empty when it ends. */
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    // the factory presets (Presets.h) are the host's programs
    int getNumPrograms() override { return int (presets::factory().size()); }
    int getCurrentProgram() override { return program_; }
    void setCurrentProgram (int index) override; // the one in force again changes nothing, so a restored project keeps its own settings
    const juce::String getProgramName (int index) override;
    /** Sets every control from a factory preset, even the one in force (the panel's choice). */
    void chooseFactory (int index);
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;

    /** What the meters show, for the panel: dB and LUFS. */
    struct Reading
    {
        float reduction = 0, gain = 0, momentary = -70, shortTerm = -70, integrated = -70, truePeak = -70;
    };
    Reading reading() const;
    /** The integrated reading starts again, as at the start of playing. From any thread. */
    void resetIntegrated() { resetAsked_ = true; }
    /** The parametric EQ's bands as the controls stand now: for the panel's curve. */
    fx::ParamEq::Settings peqSettings() const;
    /** Its low cut in Hz; 20 or less is off. */
    float peqLowCut() const { return get (ids::peqLowCut); }

private:
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int index, bool starting) override;
    static constexpr int kChunk = 512; // the Airwindows effects' buffers take at most this
    static constexpr int kSections = 5; // peq, glue, tape, air, louder
    void apply();
    float get (const char* id) const { return raw_[size_t (std::find (ids::all.begin(), ids::all.end(), id) - ids::all.begin())]->load(); }
    bool on (const char* id) const { return get (id) > 0.5f; }
    void run (int section, float* l, float* r, int n);
    void startEmpty (int section);
    void level (int samples); // the leveller, after each 100 ms the output's loudness moved
    void meters (int samples);
    void set (juce::RangedAudioParameter* meter, float value, float step);

    std::array<std::atomic<float>*, ids::all.size()> raw_ {};
    std::array<juce::RangedAudioParameter*, ids::meters.size()> meters_ {};
    fx::ParamEq peq_;
    fx::Biquad lowCut_;  // the parametric EQ's low cut, before its bands
    float lowCutHz_ = 0; // as lowCut_ is set; 0: not yet
    std::unique_ptr<AudioEffect> glue_, tape_, air_, louder_;                          // in use
    std::unique_ptr<AudioEffect> glueEmpty_, tapeEmpty_, airEmpty_, louderEmpty_;     // as made: copied over one switched on
    master::MasterLimiter limit_;
    master::Loudness in_, out_;                         // before the leveller (to know silence) and at the very end
    master::TruePeak peakL_, peakR_;                    // of what comes out, for the meter
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain_ { 1.0f }; // input and leveller together
    double levelDb_ = 0;                                // the leveller's own gain
    int program_ = 1; // a new copy is Moderate (-11)
    // the leveller looks at what comes IN, over the last kHistory blocks of 100 ms (gated as R128's integrated), and at what the chain does
    // to the level on average: no loop around a 3 s output reading, which rode the song's own verses and phrases (TODONT.md)
    static constexpr int kHistory = 300;
    std::array<double, kHistory> history_ {};          // the input's 400 ms power, one per 100 ms block with sound
    double learned_ = -70;                             // the input's level as the leveller last reckoned it (gated, LUFS)
    int overFor_ = 0;                                  // blocks running that looked like a new, louder song
    int historyAt_ = 0, historyCount_ = 0;
    double chainDb_ = 0;                                // out minus (in + gain), slowly averaged: what tape, NC-17 and limiter take (negative) or add
    std::array<float, kSections> fade_ {};
    bool bypassed_ = false, wasPlaying_ = false;
    std::atomic<bool> resetAsked_ { false };
    std::array<float, kChunk> wetL_ {}, wetR_ {};
    double rate_ = 48000;
    float shownReduction_ = 0, truePeakHold_ = 0;
    double holdLeft_ = 0;
    std::array<std::atomic<float>, 6> shown_ {};        // the meters' values, for the panel
    std::array<int, ids::meters.size()> meterIndex_ {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
