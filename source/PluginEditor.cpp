// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"

namespace
{
// a grid of four columns: the auto level and the limiter on top; the equalizer box; glue, tape, air and louder side by side. The
// loudness meters stand to the right, the whole height. The parametric EQ: its low cut in the heading, its curve, then a column per band.
// Not wider: KompEaze shows the window beside its channel strips; up to about 640 px high is shown at full size (2026-12-22).
constexpr int kMargin = 12, kTop = 48, kCell = 92, kRow = 104, kTitle = 26, kGap = 8, kMeterWidth = 190;
constexpr int kControlsWidth = 4 * kCell + 3 * kGap, kWidth = 2 * kMargin + kControlsWidth + kGap + kMeterWidth;
constexpr int kEqExtra = 70, kCurveHeight = 58, kBandRow = 22; // the equalizer box is this much taller than two rows of knobs: the curve
constexpr double kCurveDb = 18;                                 // the curve's scale: as far as a band goes

struct BoxPlace
{
    const char *title, *on, *help;
    int x, y, columns, rows; // in cells, from the top left
};
constexpr BoxPlace kBoxes[] {
    { "AUTO LEVEL", ids::levelOn, "Brings the whole mix to the target loudness, slowly, as it plays: every style as loud as the next. "
                                  "Off to begin with. Off, Input alone sets the level.", 0, 0, 2, 1 },
    { "LIMITER", ids::limitOn, "Last of all: nothing goes above the ceiling, between the samples either (true peak). The sound comes about "
                               "3 ms late. The bar: how much it takes, now.", 2, 0, 2, 1 },
    { "PARAMETRIC EQ", ids::peqOn, "A low cut and four bands over 20 Hz to 20 kHz, for the whole mix: bands 1 and 4 a shelf or a bell, 2 and 3 "
                                   "bells. A band at 0 dB does nothing. The curve: what they do together.", 0, 1, 4, 2 },
    { "GLUE", ids::glueOn, "Airwindows ButterComp2: a gentle compressor that holds the mix together.", 0, 3, 1, 1 },
    { "TAPE", ids::tapeOn, "Airwindows ToTape9: tape saturation. Body and a firmer low end; the top is softened.", 1, 3, 1, 1 },
    { "AIR", ids::airOn, "Airwindows Air4: brightness up top, without harshness.", 2, 3, 1, 1 },
    { "LOUDER", ids::louderOn, "Airwindows NC-17: makes it louder by saturating, not only by limiting.", 3, 3, 1, 1 },
};
constexpr size_t kEqBox = 2;
struct KnobPlace
{
    const char *id, *name, *help;
    int x, y; // cell; in the equalizer box (y 1 and 2) its knob rows
};
constexpr KnobPlace kKnobs[] {
    { ids::levelTarget, "Target", "The loudness it brings the mix to. -9 LUFS is as loud as most records; streaming services play at -14.", 0, 0 },
    { ids::input, "Input", "The level in, before everything; the auto level adds to it.", 1, 0 },
    { ids::limitCeiling, "Ceiling", "No peak above it, between the samples either. -1 dBTP leaves room for a lossy encoder.", 2, 0 },
    { ids::glueAmount, "Amount", "How hard it holds the mix.", 0, 3 },
    { ids::tapeDrive, "Drive", "How hard the tape is driven.", 1, 3 },
    { ids::airAmount, "Amount", "How much air.", 2, 3 },
    { ids::louderDb, "Amount", "How much louder, in dB.", 3, 3 },
};
/** The parametric EQ: a column per band, frequency and gain as knobs, Q (and the outer bands' type) on the row above them. */
struct PeqKnob
{
    const char *id, *name, *help;
    int band, row; // row 0: the small row above the knobs; 1 and 2 the knob rows
};
constexpr PeqKnob kPeqKnobs[] {
    { ids::peq1Hz, "1 Freq", "Band 1's frequency.", 0, 1 },
    { ids::peq1Db, "1 Gain", "Raises or lowers band 1.", 0, 2 },
    { ids::peq1Q, "Q", "Band 1's Q: higher is narrower. For a shelf, how steep: 0.71 is the usual.", 0, 0 },
    { ids::peq2Hz, "2 Freq", "Band 2's frequency: the middle of its bell.", 1, 1 },
    { ids::peq2Db, "2 Gain", "Raises or lowers band 2.", 1, 2 },
    { ids::peq2Q, "Q", "Band 2's Q, the width of its bell: higher is narrower.", 1, 0 },
    { ids::peq3Hz, "3 Freq", "Band 3's frequency: the middle of its bell.", 2, 1 },
    { ids::peq3Db, "3 Gain", "Raises or lowers band 3.", 2, 2 },
    { ids::peq3Q, "Q", "Band 3's Q, the width of its bell: higher is narrower.", 2, 0 },
    { ids::peq4Hz, "4 Freq", "Band 4's frequency.", 3, 1 },
    { ids::peq4Db, "4 Gain", "Raises or lowers band 4.", 3, 2 },
    { ids::peq4Q, "Q", "Band 4's Q: higher is narrower. For a shelf, how steep: 0.71 is the usual.", 3, 0 },
};
constexpr int kTypeWidth = 42; // bands 1 and 4: the shelf/bell button left of the Q

juce::Rectangle<int> cell (int x, int y)
{
    // rows 1 and 2 are one box (the equalizer); the others each start a box of their own, under a title
    const int top = kTop + kTitle + y * kRow + (y >= 1 ? kTitle + kGap : 0) + (y >= 3 ? kTitle + kGap + kEqExtra : 0);
    return { kMargin + x * (kCell + kGap), top, kCell, kRow - 4 };
}
juce::Rectangle<int> box (const BoxPlace& b)
{
    const auto first = cell (b.x, b.y), last = cell (b.x + b.columns - 1, b.y + b.rows - 1);
    auto area = first.getUnion (last).withTop (first.getY() - kTitle).withHeight (last.getBottom() - first.getY() + kTitle + 4);
    return b.y == 1 ? area.withHeight (area.getHeight() + kEqExtra) : area;
}
const juce::Rectangle<int> kEqArea = box (kBoxes[kEqBox]);
juce::Rectangle<int> curveArea() { return kEqArea.reduced (10, 0).withTrimmedTop (kTitle).withHeight (kCurveHeight); }
/** In the equalizer box: row 0 the small row under the curve, rows 1 and 2 the knobs. */
juce::Rectangle<int> eqCell (int column, int row)
{
    const int x = kMargin + column * (kCell + kGap), small = curveArea().getBottom() + 5, knobs = small + kBandRow + 5;
    if (row == 0)
        return { x, small, kCell, kBandRow };
    const int rowHeight = (kEqArea.getBottom() - 4 - knobs) / 2;
    return { x, knobs + (row - 1) * rowHeight, kCell, rowHeight - 4 };
}
/** The low cut, a bar in the heading between the title and the switch. */
juce::Rectangle<int> lowCutBar() { return { kEqArea.getX() + 130, kEqArea.getY() + 3, kEqArea.getWidth() - 130 - 50, 20 }; }
} // namespace

PluginEditor::PluginEditor (PluginProcessor& p) : AudioProcessorEditor (p), processor_ (p)
{
    setLookAndFeel (&look_);
    auto addBox = [&] (const char* title, juce::Rectangle<int> area, const char* on, const char* help) {
        auto& made = boxes_.emplace_back (Box { title, area, std::make_unique<juce::ToggleButton>(), nullptr });
        made.on->setTooltip (help);
        addAndMakeVisible (*made.on);
        made.onAttachment = std::make_unique<State::ButtonAttachment> (p.state, on, *made.on);
        return made.on.get();
    };
    for (const auto& b : kBoxes)
        addBox (b.title, box (b), b.on, b.help);
    auto addKnob = [&] (const char* id, const char* name, const char* help, juce::Rectangle<int> where, bool small) {
        auto& made = knobs_.emplace_back (Knob { std::make_unique<juce::Slider> (small ? juce::Slider::LinearBar : juce::Slider::RotaryHorizontalVerticalDrag,
                                                     small ? juce::Slider::TextBoxLeft : juce::Slider::TextBoxBelow),
            nullptr, name, !small });
        auto& s = *made.slider;
        s.setName (name);
        s.setTooltip (help);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxTextColourId, small ? tw::colours::text : tw::colours::dim);
        addAndMakeVisible (s);
        made.attachment = std::make_unique<State::SliderAttachment> (p.state, id, s);
        auto* parameter = p.state.getParameter (id);
        s.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
        if (small)
        {
            s.textFromValueFunction = id == ids::peqLowCut ? std::function<juce::String (double)> ([] (double v) {
                return v <= 20.5 ? juce::String ("Low cut: off") : "Low cut: " + juce::String (juce::roundToInt (v)) + " Hz"; })
                                                           : [] (double v) { return "Q " + juce::String (v, 2); };
            s.updateText();
        }
        s.setBounds (small ? where : where.reduced (4, 0));
    };
    for (const auto& k : kKnobs)
        addKnob (k.id, k.name, k.help, cell (k.x, k.y), false);
    addKnob (ids::peqLowCut, "Low Cut", "Takes away what is below: drag it. At the far left (20 Hz) it is off.", lowCutBar(), true);
    for (const auto& k : kPeqKnobs)
    {
        auto where = eqCell (k.band, k.row);
        if (k.row == 0) // the type, or the word Bell, left of the Q
            where = where.withTrimmedLeft (kTypeWidth + 4);
        addKnob (k.id, k.name, k.help, where, k.row == 0);
    }
    for (size_t i = 0; i < peqTypes_.size(); ++i)
    {
        auto& b = peqTypes_[i];
        b.setClickingTogglesState (true);
        b.setTooltip (i == 0 ? "Band 1: a low shelf (all below the frequency) or a bell (around it). Click to change."
                             : "Band 4: a high shelf (all above the frequency) or a bell (around it). Click to change.");
        b.onStateChange = [&b] { b.setButtonText (b.getToggleState() ? "Bell" : "Shelf"); };
        b.setColour (juce::TextButton::buttonColourId, tw::colours::module);
        b.setColour (juce::TextButton::buttonOnColourId, tw::colours::module); // the word says which: no colour for one of the two
        b.setColour (juce::TextButton::textColourOffId, tw::colours::text);
        b.setColour (juce::TextButton::textColourOnId, tw::colours::text);
        addAndMakeVisible (b);
        peqTypeAttachments_[i] = std::make_unique<State::ButtonAttachment> (p.state, i == 0 ? ids::peq1Type : ids::peq4Type, b);
        b.setButtonText (b.getToggleState() ? "Bell" : "Shelf");
        b.setBounds (eqCell (i == 0 ? 0 : 3, 0).withWidth (kTypeWidth));
    }
    shownPeq_ = p.peqSettings();
    shownLowCut_ = p.peqLowCut();
    shownOn_ = p.state.getRawParameterValue (ids::peqOn)->load() > 0.5f;

    for (int i = 0; i < p.getNumPrograms(); ++i)
        presets_.addItem (p.getProgramName (i), i + 1);
    presets_.setSelectedId (p.getCurrentProgram() + 1, juce::dontSendNotification);
    presets_.setTooltip ("Factory presets: how loud, and how much of the sound. Every control is set; turn any of them afterwards.");
    presets_.onChange = [this] {
        if (presets_.getSelectedId() > 0)
            processor_.chooseFactory (presets_.getSelectedId() - 1);
    };
    addAndMakeVisible (presets_);
    setSize (kWidth, cell (0, 3).getBottom() + 4 + kMargin);
    shown_ = processor_.reading();
    startTimerHz (30);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<int> PluginEditor::meterArea() const { return { kMargin + kControlsWidth + kGap, kTop, kMeterWidth, getHeight() - kMargin - kTop }; }
/** The limiter's own bar, in its box's second cell. */
static juce::Rectangle<int> reductionBar() { return cell (3, 0).reduced (38, 4).withTrimmedBottom (26); }
/** Reduction as it is said: 0.0 dB, else minus. */
static juce::String reductionText (float db) { return (db < 0.05f ? juce::String ("0.0") : juce::String (-db, 1)) + " dB"; }

void PluginEditor::timerCallback()
{
    if (presets_.getSelectedId() != processor_.getCurrentProgram() + 1) // the host chose one
        presets_.setSelectedId (processor_.getCurrentProgram() + 1, juce::dontSendNotification);
    const auto peq = processor_.peqSettings();
    const float lowCut = processor_.peqLowCut();
    const bool on = processor_.state.getRawParameterValue (ids::peqOn)->load() > 0.5f;
    if (!(peq == shownPeq_) || lowCut != shownLowCut_ || on != shownOn_)
    {
        shownPeq_ = peq;
        shownLowCut_ = lowCut;
        shownOn_ = on;
        repaint (curveArea());
    }
    const auto now = processor_.reading();
    auto moved = [] (float a, float b) { return std::abs (a - b) > 0.05f; };
    if (moved (now.reduction, shown_.reduction) || moved (now.gain, shown_.gain) || moved (now.momentary, shown_.momentary) || moved (now.shortTerm, shown_.shortTerm)
        || moved (now.integrated, shown_.integrated) || moved (now.truePeak, shown_.truePeak))
    {
        shown_ = now;
        repaint (meterArea());
        repaint (reductionBar().expanded (30, 4));
    }
}

void PluginEditor::mouseDown (const juce::MouseEvent& e)
{
    if (meterArea().contains (e.getPosition()))
        processor_.resetIntegrated();
}

void PluginEditor::resized()
{
    presets_.setBounds (getWidth() - kMargin - 200, 10, 200, 26);
    for (auto& b : boxes_)
        b.on->setBounds (b.area.getRight() - 35, b.area.getY() + 3, 32, 20); // narrow: LOUDER's title must fit beside it in one cell
}

void PluginEditor::paint (juce::Graphics& g)
{
    using namespace tw::colours;
    g.fillAll (background);
    g.setColour (text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("TOMMYMASTER", kMargin, 10, 220, 26, juce::Justification::centredLeft);
    auto frame = [&] (juce::Rectangle<int> b, const char* title) {
        g.setColour (panel);
        g.fillRoundedRectangle (b.toFloat(), 6.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (b.toFloat(), 6.0f, 1.0f);
        g.setColour (dim);
        const bool narrow = b.getWidth() <= kCell; // one cell: the title and the switch share 92 px
        g.setFont (juce::FontOptions (narrow ? 11.0f : 12.0f, juce::Font::bold));
        g.drawText (title, b.withHeight (kTitle).withTrimmedLeft (narrow ? 8 : 10), juce::Justification::centredLeft);
    };
    for (const auto& b : boxes_)
        frame (b.area, b.title);
    g.setColour (text);
    g.setFont (juce::FontOptions (13.5f));
    for (const auto& k : knobs_)
        if (k.named)
        {
            const auto b = k.slider->getBounds();
            g.drawText (k.name, b.getX(), b.getY() + tw::knobDiameter (b.getWidth(), b.getHeight()) + tw::kKnobGap, b.getWidth(), tw::kKnobNameHeight,
                juce::Justification::centred);
        }

    { // the inner bands are bells: their row says so
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.5f));
        for (const int band : { 1, 2 })
            g.drawText ("Bell", eqCell (band, 0).withWidth (kTypeWidth), juce::Justification::centredLeft);
    }
    paintCurve (g);

    // the limiter's bar: down from the top, full at 12 dB
    {
        const auto r = reductionBar().toFloat();
        g.setColour (module);
        g.fillRoundedRectangle (r, 3.0f);
        if (shown_.reduction > 0)
        {
            g.setColour (accent);
            g.fillRoundedRectangle (r.withHeight (r.getHeight() * juce::jlimit (0.0f, 1.0f, shown_.reduction / 12)), 3.0f);
        }
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (reductionText (shown_.reduction), cell (3, 0).withTop (r.toNearestInt().getBottom() + 2).withHeight (20), juce::Justification::centred);
    }

    // the meters: the loudness over 3 s, large; now, over the piece; the true peak; what the auto level gives
    const auto m = meterArea();
    frame (m, "LOUDNESS");
    auto value = [] (float v, const char* unit) { return v <= -69.9f ? juce::String ("-") : juce::String (v, 1) + " " + unit; };
    const auto target = processor_.state.getRawParameterValue (ids::levelTarget)->load();
    auto row = [&] (int y, int h) { return m.reduced (12, 0).withTop (m.getY() + y).withHeight (h); };
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Short-term", row (kTitle + 6, 16), juce::Justification::centredLeft);
    g.setColour (text);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText (value (shown_.shortTerm, "LUFS"), row (kTitle + 22, 38), juce::Justification::centredLeft);
    // a bar from -30 to 0 LUFS with the target marked
    {
        const auto r = row (kTitle + 66, 10).toFloat();
        auto x = [&] (float l) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (l + 30) / 30); };
        g.setColour (module);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (r.withRight (x (shown_.shortTerm)), 3.0f);
        g.setColour (text);
        g.fillRect (juce::Rectangle<float> (x (target) - 1, r.getY() - 3, 2, r.getHeight() + 6));
    }
    auto small = [&] (int i, const juce::String& name, const juce::String& v, bool warn = false) {
        const auto r = row (kTitle + 92 + i * 24, 20);
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (name, r, juce::Justification::centredLeft);
        g.setColour (warn ? hot : text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (v, r, juce::Justification::centredRight);
    };
    small (0, "Target", value (target, "LUFS"));
    small (1, "Momentary", value (shown_.momentary, "LUFS"));
    small (2, "Integrated", value (shown_.integrated, "LUFS"));
    small (3, "True peak", value (shown_.truePeak, "dBTP"), shown_.truePeak > 0);
    small (4, "Auto level", (shown_.gain >= 0 ? "+" : "") + juce::String (shown_.gain, 1) + " dB");
    small (5, "Limiter", reductionText (shown_.reduction));
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.5f));
    g.drawFittedText ("Integrated: the average loudness since you pressed Play. Click here to reset it.", row (m.getHeight() - 44, 36),
                      juce::Justification::centredLeft, 3);
}

void PluginEditor::paintCurve (juce::Graphics& g) const
{
    using namespace tw::colours;
    const auto r = curveArea().toFloat();
    g.setColour (module);
    g.fillRoundedRectangle (r, 3.0f);
    auto x = [&] (double hz) { return r.getX() + r.getWidth() * float (std::log (hz / 20) / std::log (1000.0)); };
    auto y = [&] (double db) { return r.getCentreY() - r.getHeight() * 0.46f * float (std::clamp (db, -kCurveDb, kCurveDb) / kCurveDb); };
    g.setColour (panelEdge);
    for (const double hz : { 100.0, 1000.0, 10000.0 })
        g.drawVerticalLine (juce::roundToInt (x (hz)), r.getY(), r.getBottom());
    for (const double db : { -12.0, 12.0 })
        g.drawHorizontalLine (juce::roundToInt (y (db)), r.getX(), r.getRight());
    g.setColour (dim);
    g.drawHorizontalLine (juce::roundToInt (y (0)), r.getX(), r.getRight());
    g.setFont (juce::FontOptions (10.5f));
    for (const auto& [hz, label] : { std::pair { 100.0, "100" }, std::pair { 1000.0, "1k" }, std::pair { 10000.0, "10k" } })
        g.drawText (label, juce::Rectangle<float> (x (hz) + 2, r.getBottom() - 13, 30, 12), juce::Justification::centredLeft);
    g.drawText ("+12", juce::Rectangle<float> (r.getX() + 3, y (12) - 12, 30, 12), juce::Justification::centredLeft);
    g.drawText ("-12", juce::Rectangle<float> (r.getX() + 3, y (-12), 30, 12), juce::Justification::centredLeft);

    // copies for drawing, never the ones that play
    fx::ParamEq peq;
    peq.prepare (48000);
    peq.set (shownPeq_, true);
    fx::Biquad lowCut;
    lowCut.lowCut (48000, shownLowCut_);
    juce::Path path;
    for (int i = 0; i <= int (r.getWidth()); ++i)
    {
        const double hz = 20 * std::pow (1000.0, i / double (r.getWidth()));
        const float px = r.getX() + float (i), py = y (peq.responseDb (hz) + (shownLowCut_ > 20.5f ? lowCut.gainDb (48000, hz) : 0.0));
        i == 0 ? path.startNewSubPath (px, py) : path.lineTo (px, py);
    }
    g.setColour (shownOn_ ? accent : dim);
    g.strokePath (path, juce::PathStrokeType (shownOn_ ? 2.0f : 1.2f));
}
