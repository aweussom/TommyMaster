// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace
{
constexpr double kFadeSeconds = 0.02;     // a section switched on or off fades in or out, so it never clicks
constexpr double kQuiet = -50;            // LUFS in: under it the leveller holds still (a pause, the end of a song)
constexpr double kLevelLow = -12, kLevelHigh = 24; // dB: how far the leveller goes
constexpr double kDeadBand = 0.25;        // dB: closer than this to the gain it wants, it leaves the level alone
constexpr double kUpPerBlock = 0.1, kDownPerBlock = 0.2; // dB per 100 ms at most once it knows the song: up 1 dB a second, down 2
constexpr double kStartPerBlock = 0.6;    // dB per 100 ms in the first 3 s of sound: it finds the level quickly, then holds it
constexpr double kStartDownPerBlock = 1.5; // dB per 100 ms down in those first 3 s: a song far louder than the gain it found comes down at once
constexpr double kNewSong = 6;           // LU: input this far over what the leveller has learned, while the output stays kOver over the target
constexpr double kOver = 4;              // for kOverBlocks running, is a new song, not a louder bar or a kick: learn again
constexpr int kOverBlocks = 5;           // (a chorus with the gain right stays near the target)
constexpr double kChainSeconds = 10;      // what the chain takes, averaged this long
constexpr double kHoldAbove = 6;          // dB the chain takes off the level it was given (saturation and limiting): more, and it raises no further

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto number = [&] (const char* id, const char* name, float lo, float hi, float value, const char* unit, int decimals, float centre = 0) {
        NormalisableRange<float> range (lo, hi);
        if (centre > 0)
            range.setSkewForCentre (centre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, value,
            AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction (
                [decimals, unit = String (unit)] (float v, int) { return String (v, decimals) + (unit.isEmpty() ? "" : " " + unit); })));
    };
    auto toggle = [&] (const char* id, const char* name, bool value) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, value)); };
    auto meter = [&] (const char* id, const char* name, float lo, float hi, float value, const char* unit, AudioProcessorParameter::Category kind) {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi), value,
            AudioParameterFloatAttributes()
                .withLabel (unit)
                .withAutomatable (false)
                .withCategory (kind) // VST3: read-only
                .withStringFromValueFunction ([unit = String (unit)] (float v, int) { return String (v, 1) + " " + unit; })));
    };
    toggle (ids::levelOn, "Auto Level", false); // off unless switched on (the user, 2026-12-24): a host or the user turns it on
    number (ids::levelTarget, "Auto Level Target", -16, -6, -11, "LUFS", 1); // -11: the user by ear, 2026-12-19
    number (ids::input, "Input", -24, 24, 0, "dB", 1);
    // the parametric EQ: TommyFX's, the same ids, names and ranges, and a low cut. Off, as every preset leaves it
    auto choice = [&] (const char* id, const char* name, StringArray values, int value) {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, values, value));
    };
    toggle (ids::peqOn, "PEQ", false);
    number (ids::peqLowCut, "PEQ Low Cut", 20, 500, 20, "Hz", 0, 80);
    choice (ids::peq1Type, "PEQ 1 Type", { "Shelf", "Bell" }, 0);
    number (ids::peq1Hz, "PEQ 1 Frequency", 20, 20000, 100, "Hz", 0, 1000);
    number (ids::peq1Db, "PEQ 1 Gain", -18, 18, 0, "dB", 1);
    number (ids::peq1Q, "PEQ 1 Q", 0.1f, 10, 0.71f, "", 2, 1);
    number (ids::peq2Hz, "PEQ 2 Frequency", 20, 20000, 400, "Hz", 0, 1000);
    number (ids::peq2Db, "PEQ 2 Gain", -18, 18, 0, "dB", 1);
    number (ids::peq2Q, "PEQ 2 Q", 0.1f, 10, 0.7f, "", 2, 1);
    number (ids::peq3Hz, "PEQ 3 Frequency", 20, 20000, 2500, "Hz", 0, 1000);
    number (ids::peq3Db, "PEQ 3 Gain", -18, 18, 0, "dB", 1);
    number (ids::peq3Q, "PEQ 3 Q", 0.1f, 10, 0.7f, "", 2, 1);
    choice (ids::peq4Type, "PEQ 4 Type", { "Shelf", "Bell" }, 0);
    number (ids::peq4Hz, "PEQ 4 Frequency", 20, 20000, 8000, "Hz", 0, 1000);
    number (ids::peq4Db, "PEQ 4 Gain", -18, 18, 0, "dB", 1);
    number (ids::peq4Q, "PEQ 4 Q", 0.1f, 10, 0.71f, "", 2, 1);
    toggle (ids::glueOn, "Glue", true);
    number (ids::glueAmount, "Glue Amount", 0, 100, 40, "%", 0);
    toggle (ids::tapeOn, "Tape", true);
    number (ids::tapeDrive, "Tape Drive", 0, 100, 50, "%", 0);
    toggle (ids::airOn, "Air", true);
    number (ids::airAmount, "Air Amount", 0, 100, 55, "%", 0);
    toggle (ids::louderOn, "Louder", true);
    number (ids::louderDb, "Louder Amount", 0, 12, 3, "dB", 1);
    toggle (ids::limitOn, "Limiter", true);
    number (ids::limitCeiling, "Limiter Ceiling", -3, 0, -1, "dBTP", 1);
    using C = AudioProcessorParameter;
    meter (ids::limitReduction, "Limiter Reduction", 0, 24, 0, "dB", C::compressorLimiterGainReductionMeter);
    meter (ids::levelGain, "Auto Level Gain", -12, 24, 0, "dB", C::otherMeter);
    meter (ids::meterMomentary, "Loudness Momentary", -70, 0, -70, "LUFS", C::otherMeter);
    meter (ids::meterShort, "Loudness Short-Term", -70, 0, -70, "LUFS", C::otherMeter);
    meter (ids::meterIntegrated, "Loudness Integrated", -70, 0, -70, "LUFS", C::otherMeter);
    meter (ids::meterTruePeak, "True Peak", -70, 6, -70, "dBTP", C::outputMeter);
    return l;
}
} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      state (*this, nullptr, "TommyMaster", layout())
{
    for (size_t i = 0; i < raw_.size(); ++i)
        raw_[i] = state.getRawParameterValue (ids::all[i]);
    for (size_t i = 0; i < meters_.size(); ++i)
    {
        meters_[i] = state.getParameter (ids::meters[i]);
        meterIndex_[i] = meters_[i]->getParameterIndex();
    }
    for (size_t i = 2; i < shown_.size(); ++i)
        shown_[i] = -70; // LUFS and dBTP: nothing yet
    for (auto* parameter : getParameters())
        parameter->addListener (this);
    glue_ = aw::make_ButterComp2(), glueEmpty_ = aw::make_ButterComp2();
    tape_ = aw::make_ToTape9(), tapeEmpty_ = aw::make_ToTape9();
    air_ = aw::make_Air4(), airEmpty_ = aw::make_Air4();
    louder_ = aw::make_NCSeventeen(), louderEmpty_ = aw::make_NCSeventeen();
    limit_.prepare (rate_);
    setLatencySamples (limit_.latency());
}

PluginProcessor::~PluginProcessor()
{
    for (auto* parameter : getParameters())
        parameter->removeListener (this);
}

void PluginProcessor::parameterValueChanged (int, float) {}

void PluginProcessor::parameterGestureChanged (int index, bool starting)
{
    // a user who takes hold of a section's control switches the section on; automation and a host's own settings do not (no gesture)
    if (!starting || std::find (meterIndex_.begin(), meterIndex_.end(), index) != meterIndex_.end())
        return;
    const auto* parameter = dynamic_cast<const juce::AudioProcessorParameterWithID*> (getParameters()[index]);
    if (parameter == nullptr)
        return;
    const auto id = parameter->paramID;
    const auto onId = id.upToFirstOccurrenceOf ("_", false, false) + "_on";
    if (id != onId)
        if (auto* on = state.getParameter (onId); on != nullptr && on->getValue() < 0.5f)
            on->setValueNotifyingHost (1.0f);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void PluginProcessor::prepareToPlay (double rate, int)
{
    rate_ = rate;
    for (auto* e : { glue_.get(), glueEmpty_.get(), tape_.get(), tapeEmpty_.get(), air_.get(), airEmpty_.get(), louder_.get(), louderEmpty_.get() })
        e->setSampleRate (float (rate));
    peq_.prepare (rate);
    lowCut_.clear();
    lowCutHz_ = 0;
    limit_.prepare (rate);
    in_.prepare (rate);
    out_.prepare (rate);
    peakL_.clear();
    peakR_.clear();
    for (int s = 0; s < kSections; ++s)
        startEmpty (s);
    apply();
    fade_ = { on (ids::peqOn) ? 1.0f : 0.0f, on (ids::glueOn) ? 1.0f : 0.0f, on (ids::tapeOn) ? 1.0f : 0.0f, on (ids::airOn) ? 1.0f : 0.0f,
              on (ids::louderOn) ? 1.0f : 0.0f };
    historyAt_ = historyCount_ = 0;
    chainDb_ = 0;
    gain_.reset (rate, 0.1);
    gain_.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (float (get (ids::input) + levelDb_)));
    setLatencySamples (limit_.latency());
}

void PluginProcessor::startEmpty (int section)
{
    switch (section)
    {
        case 0: peq_.clear(), lowCut_.clear(); break;
        case 1: aw::copy_ButterComp2 (*glue_, *glueEmpty_); break;
        case 2: aw::copy_ToTape9 (*tape_, *tapeEmpty_); break;
        case 3: aw::copy_Air4 (*air_, *airEmpty_); break;
        default: aw::copy_NCSeventeen (*louder_, *louderEmpty_); break;
    }
}

fx::ParamEq::Settings PluginProcessor::peqSettings() const
{
    return { fx::ParamEq::Band { get (ids::peq1Type) > 0.5f, get (ids::peq1Hz), get (ids::peq1Db), get (ids::peq1Q) },
             fx::ParamEq::Band { true, get (ids::peq2Hz), get (ids::peq2Db), get (ids::peq2Q) },
             fx::ParamEq::Band { true, get (ids::peq3Hz), get (ids::peq3Db), get (ids::peq3Q) },
             fx::ParamEq::Band { get (ids::peq4Type) > 0.5f, get (ids::peq4Hz), get (ids::peq4Db), get (ids::peq4Q) } };
}

void PluginProcessor::apply()
{
    peq_.set (peqSettings());
    if (const float hz = get (ids::peqLowCut); hz != lowCutHz_)
    {
        lowCutHz_ = hz;
        lowCut_.lowCut (rate_, std::min (double (hz), 0.45 * rate_));
    }
    // the Airwindows effects' own controls, 0 to 1; what is not ours to turn stays where the listening page had it (common/TODO.md)
    glue_->setParameter (0, 0.01f * get (ids::glueAmount));
    glue_->setParameter (1, 0.5f); // its output: as it is
    glue_->setParameter (2, 1.0f); // all of it
    for (int i = 0; i < 9; ++i)
        tape_->setParameter (i, i == 0 ? 0.01f * get (ids::tapeDrive) : 0.5f); // ToTape9: input, then his defaults
    air_->setParameter (0, 0.01f * get (ids::airAmount));
    air_->setParameter (1, 0.5f);
    air_->setParameter (2, 0.52f);
    air_->setParameter (3, 1.0f);
    louder_->setParameter (0, get (ids::louderDb) / 24.0f); // NC-17's LOUDER goes to 24 dB
    louder_->setParameter (1, 1.0f);
    limit_.setCeiling (get (ids::limitCeiling));
}

void PluginProcessor::run (int section, float* l, float* r, int n)
{
    float* io[] { l, r };
    switch (section)
    {
        case 0:
            if (lowCutHz_ > 20.5f)
                for (int i = 0; i < n; ++i)
                {
                    l[i] = float (lowCut_.run (0, l[i]));
                    r[i] = float (lowCut_.run (1, r[i]));
                }
            peq_.process (l, r, n);
            break;
        case 1: glue_->processReplacing (io, io, n); break;
        case 2: tape_->processReplacing (io, io, n); break;
        case 3: air_->processReplacing (io, io, n); break;
        default: louder_->processReplacing (io, io, n); break;
    }
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    bypassed_ = true;
    if (getTotalNumInputChannels() < 2 && buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    limit_.takeLowest();
    meters (buffer.getNumSamples()); // nothing is limited: the meter falls
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (getTotalNumInputChannels() < 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    bool playing = wasPlaying_;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            playing = position->getIsPlaying();
    if ((playing && !wasPlaying_) || resetAsked_.exchange (false)) // a piece starts: its integrated loudness starts again, and the leveller
    {                                                               // learns it afresh from the gain it has (a quiet piece before can leave it high)
        out_.resetIntegrated();
        historyCount_ = historyAt_ = 0;
        if (!on (ids::levelOn)) // off as the piece starts: as it came from the first sample, not still at the last piece's gain
        {
            levelDb_ = 0;
            gain_.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (get (ids::input)));
        }
    }
    wasPlaying_ = playing;
    apply();

    if (bypassed_) // back from the host's bypass: every section starts empty and fades in
    {
        bypassed_ = false;
        fade_.fill (0);
        limit_.clear();
    }
    const std::array<bool, kSections> now { on (ids::peqOn), on (ids::glueOn), on (ids::tapeOn), on (ids::airOn), on (ids::louderOn) };
    const float step = float (1 / (kFadeSeconds * rate_));
    for (int at = 0; at < n; at += kChunk)
    {
        const int m = juce::jmin (kChunk, n - at);
        float* l = buffer.getWritePointer (0, at);
        float* r = buffer.getWritePointer (1, at);
        in_.process (l, r, m);
        gain_.setTargetValue (juce::Decibels::decibelsToGain (float (get (ids::input) + levelDb_)));
        for (int i = 0; i < m; ++i)
        {
            const float g = gain_.getNextValue();
            l[i] *= g;
            r[i] *= g;
        }
        for (int s = 0; s < kSections; ++s)
        {
            float& f = fade_[size_t (s)];
            if (f == 0 && !now[size_t (s)])
                continue;
            if (f == 0) // switched on: it starts empty
                startEmpty (s);
            if (f == 1 && now[size_t (s)])
                run (s, l, r, m);
            else // switched on or off: from one to the other over kFadeSeconds
            {
                std::copy (l, l + m, wetL_.data());
                std::copy (r, r + m, wetR_.data());
                run (s, wetL_.data(), wetR_.data(), m);
                for (int i = 0; i < m; ++i)
                {
                    f = juce::jlimit (0.0f, 1.0f, f + (now[size_t (s)] ? step : -step));
                    l[i] += f * (wetL_[size_t (i)] - l[i]);
                    r[i] += f * (wetR_[size_t (i)] - r[i]);
                }
            }
        }
        limit_.process (l, r, m, on (ids::limitOn));
        out_.process (l, r, m);
        for (int i = 0; i < m; ++i)
        {
            float pl = 0, pr = 0;
            peakL_.push (l[i], pl);
            peakR_.push (r[i], pr);
            truePeakHold_ = std::max ({ truePeakHold_, pl, pr });
        }
        if (out_.takeNewBlock())
            level (m);
    }
    meters (n);
}

void PluginProcessor::level (int)
{
    // every 100 ms. Feed-forward: the gain is the target less the INPUT's loudness over the last 30 s (gated as R128's integrated, so quiet
    // passages weigh little), less what the chain itself does to the level. Verses, choruses and phrases do not move it; a quieter song does
    const double inNow = in_.momentary();
    if (!on (ids::levelOn))
    {
        // back to as it came: at once in silence (nothing to hear jump), else 2 dB a second. Switched on again, it learns afresh from there:
        // a host that knows its song (an intro near silence, then the band) switches it on as the band comes in, and nothing learnt from
        // the intro or the song before leaves the band too loud
        levelDb_ = inNow < kQuiet ? 0.0 : levelDb_ + std::clamp (-levelDb_, -kDownPerBlock, kDownPerBlock);
        historyCount_ = historyAt_ = overFor_ = 0;
        return;
    }
    if (inNow < kQuiet) // a pause or the end: hold, so the next sound does not come in too loud
        return;
    // far louder than all it has learned: a new song after a quiet one, in a host that keeps the plug-in between songs and has no transport
    // start to tell (the band came in some 10 dB over the target, on the limiter for seconds). Learn it afresh, which also brings it down fast
    overFor_ = inNow > learned_ + kNewSong && out_.momentary() > get (ids::levelTarget) + kOver ? overFor_ + 1 : 0;
    if (historyCount_ >= 30 && overFor_ >= kOverBlocks)
        historyCount_ = historyAt_ = overFor_ = 0;
    history_[size_t (historyAt_)] = std::pow (10.0, (inNow + 0.691) / 10);
    historyAt_ = (historyAt_ + 1) % kHistory;
    historyCount_ = std::min (historyCount_ + 1, kHistory);
    double all = 0;
    for (int i = 0; i < historyCount_; ++i)
        all += history_[size_t (i)];
    const double gate = all / historyCount_ * 0.1; // -10 LU under the plain mean, as R128's relative gate
    double kept = 0;
    int count = 0;
    for (int i = 0; i < historyCount_; ++i)
        if (history_[size_t (i)] >= gate)
            kept += history_[size_t (i)], ++count;
    const double inLong = -0.691 + 10 * std::log10 (kept / std::max (count, 1));
    learned_ = inLong;

    // what the chain does: out against in plus the gain, both over 400 ms, slowly averaged (0 with every section off)
    const double chainNow = out_.momentary() - (inNow + get (ids::input) + levelDb_);
    if (out_.momentary() > kQuiet)
        chainDb_ += (chainNow - chainDb_) * std::min (1.0, 0.1 / kChainSeconds * (historyCount_ < 30 ? 5 : 1));

    double want = std::clamp (get (ids::levelTarget) - inLong - get (ids::input) - chainDb_, kLevelLow, kLevelHigh);
    // past kHoldAbove, louder in is only flatter and breaks up, not louder out: no higher, and back off a little when it is well past
    const double squeezed = -chainDb_;
    if (squeezed > kHoldAbove || limit_.held() > kHoldAbove)
        want = std::min (want, squeezed > kHoldAbove + 1 ? levelDb_ - 0.1 : levelDb_);
    if (std::abs (want - levelDb_) < kDeadBand)
        return;
    const bool start = historyCount_ < 30;
    levelDb_ = std::clamp (levelDb_ + std::clamp (want - levelDb_, -(start ? kStartDownPerBlock : kDownPerBlock), start ? kStartPerBlock : kUpPerBlock),
                           kLevelLow, kLevelHigh);
}

void PluginProcessor::set (juce::RangedAudioParameter* meter, float value, float step)
{
    const float before = meter->convertFrom0to1 (meter->getValue());
    if (std::abs (value - before) >= step) // read-only: a host shows it, records nothing
        meter->setValueNotifyingHost (meter->convertTo0to1 (meter->getNormalisableRange().snapToLegalValue (value)));
}

void PluginProcessor::meters (int samples)
{
    const double seconds = samples / rate_;
    const float lowest = limit_.takeLowest();
    const float db = lowest < 1 ? -20 * std::log10 (std::max (lowest, 1e-6f)) : 0.0f;
    shownReduction_ = std::max (db, shownReduction_ - float (20 * seconds)); // up at once, down 20 dB a second
    if (shownReduction_ < 0.05f)
        shownReduction_ = 0;
    // the true peak is held 2 s, then falls 20 dB a second
    const float tp = truePeakHold_ > 0 ? 20 * std::log10 (truePeakHold_) : -70.0f;
    if (tp >= shown_[5].load())
    {
        shown_[5] = tp;
        holdLeft_ = 2;
    }
    else if ((holdLeft_ -= seconds) <= 0)
        shown_[5] = std::max ({ tp, shown_[5].load() - float (20 * seconds), -70.0f });
    truePeakHold_ = 0;
    shown_[0] = shownReduction_;
    shown_[1] = float (levelDb_);
    shown_[2] = float (out_.momentary());
    shown_[3] = float (out_.shortTerm());
    shown_[4] = float (out_.integrated());
    for (size_t i = 0; i < meters_.size(); ++i)
        set (meters_[i], shown_[i].load(), i == 0 ? 0.05f : 0.1f);
}

PluginProcessor::Reading PluginProcessor::reading() const
{
    return { shown_[0].load(), shown_[1].load(), shown_[2].load(), shown_[3].load(), shown_[4].load(), shown_[5].load() };
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto tree = state.copyState();
    for (const auto* id : ids::meters) // meters, not settings
        tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
    tree.setProperty ("program", program_, nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, dest);
}

void PluginProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        const auto tree = juce::ValueTree::fromXml (*xml);
        // the program first: a host that then sets its program to the same number changes nothing
        program_ = juce::jlimit (0, getNumPrograms() - 1, int (tree.getProperty ("program", 1)));
        state.replaceState (tree);
    }
}

void PluginProcessor::setCurrentProgram (int index)
{
    if (index != program_)
        chooseFactory (index);
}

void PluginProcessor::chooseFactory (int index)
{
    if (!juce::isPositiveAndBelow (index, getNumPrograms()))
        return;
    const auto& preset = presets::factory()[size_t (index)];
    for (const auto* id : ids::all)
    {
        auto* q = state.getParameter (id);
        float value = q->convertFrom0to1 (q->getDefaultValue());
        for (const auto& [name, v] : preset.values)
            if (juce::String (name) == id)
                value = v;
        q->setValueNotifyingHost (q->convertTo0to1 (value)); // no gesture: a section it leaves off stays off
    }
    program_ = index;
}

const juce::String PluginProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String (presets::factory()[size_t (index)].name) : juce::String();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new PluginEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
