// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"

namespace
{
// a grid of four columns: the auto level and the limiter on top; the equalizer's two rows; glue, tape, air and louder side by side. The
// loudness meters stand to the right, the whole height.
constexpr int kMargin = 12, kTop = 48, kCell = 92, kRow = 104, kTitle = 26, kGap = 8, kMeterWidth = 190;
constexpr int kControlsWidth = 4 * kCell + 3 * kGap, kWidth = 2 * kMargin + kControlsWidth + kGap + kMeterWidth;

struct BoxPlace
{
    const char *title, *on, *help;
    int x, y, columns, rows; // in cells, from the top left
};
constexpr BoxPlace kBoxes[] {
    { "AUTO LEVEL", ids::levelOn, "Brings the whole mix to the target loudness, slowly, as it plays: every style as loud as the next. "
                                  "Off, Input alone sets the level.", 0, 0, 2, 1 },
    { "LIMITER", ids::limitOn, "Last of all: nothing goes above the ceiling, between the samples either (true peak). The sound comes about "
                               "3 ms late. The bar: how much it takes, now.", 2, 0, 2, 1 },
    { "EQUALIZER", ids::eqOn, "Low cut, low shelf, a bell and a high shelf, for the whole mix. A band at 0 dB does nothing.", 0, 1, 4, 2 },
    { "GLUE", ids::glueOn, "Airwindows ButterComp2: a gentle compressor that holds the mix together.", 0, 3, 1, 1 },
    { "TAPE", ids::tapeOn, "Airwindows ToTape9: tape saturation. Body and a firmer low end; the top is softened.", 1, 3, 1, 1 },
    { "AIR", ids::airOn, "Airwindows Air4: brightness up top, without harshness.", 2, 3, 1, 1 },
    { "LOUDER", ids::louderOn, "Airwindows NC-17: makes it louder by saturating, not only by limiting.", 3, 3, 1, 1 },
};
struct KnobPlace
{
    const char *id, *name, *help;
    int x, y; // cell
};
constexpr KnobPlace kKnobs[] {
    { ids::levelTarget, "Target", "The loudness it brings the mix to. -9 LUFS is as loud as most records; streaming services play at -14.", 0, 0 },
    { ids::input, "Input", "The level in, before everything; the auto level adds to it.", 1, 0 },
    { ids::limitCeiling, "Ceiling", "No peak above it, between the samples either. -1 dBTP leaves room for a lossy encoder.", 2, 0 },
    { ids::eqLowCut, "Low Cut", "Takes away what is below. 20 Hz is off.", 0, 1 },
    { ids::eqLowHz, "Low Freq", "Where the low shelf starts.", 1, 1 },
    { ids::eqLowDb, "Low", "Raises or lowers what is below the low frequency.", 2, 1 },
    { ids::eqMidHz, "Mid Freq", "The middle of the bell.", 3, 1 },
    { ids::eqMidDb, "Mid", "Raises or lowers the bell.", 0, 2 },
    { ids::eqMidQ, "Width", "The bell's Q: higher is narrower.", 1, 2 },
    { ids::eqHighHz, "High Freq", "Where the high shelf starts.", 2, 2 },
    { ids::eqHighDb, "High", "Raises or lowers what is above the high frequency.", 3, 2 },
    { ids::glueAmount, "Amount", "How hard it holds the mix.", 0, 3 },
    { ids::tapeDrive, "Drive", "How hard the tape is driven.", 1, 3 },
    { ids::airAmount, "Amount", "How much air.", 2, 3 },
    { ids::louderDb, "Amount", "How much louder, in dB.", 3, 3 },
};
juce::Rectangle<int> cell (int x, int y)
{
    // rows 1 and 2 are one box (the equalizer); the others each start a box of their own, under a title
    const int top = kTop + kTitle + y * kRow + (y >= 1 ? kTitle + kGap : 0) + (y >= 3 ? kTitle + kGap : 0);
    return { kMargin + x * (kCell + kGap), top, kCell, kRow - 4 };
}
juce::Rectangle<int> box (const BoxPlace& b)
{
    const auto first = cell (b.x, b.y), last = cell (b.x + b.columns - 1, b.y + b.rows - 1);
    return first.getUnion (last).withTop (first.getY() - kTitle).withHeight (last.getBottom() - first.getY() + kTitle + 4);
}
} // namespace

PluginEditor::PluginEditor (PluginProcessor& p) : AudioProcessorEditor (p), processor_ (p)
{
    setLookAndFeel (&look_);
    for (const auto& b : kBoxes)
    {
        auto& made = boxes_.emplace_back (Box { b.title, box (b), std::make_unique<juce::ToggleButton> (b.title), nullptr });
        made.on->setTooltip (b.help);
        made.on->setButtonText ("");
        addAndMakeVisible (*made.on);
        made.onAttachment = std::make_unique<State::ButtonAttachment> (p.state, b.on, *made.on);
    }
    for (const auto& k : kKnobs)
    {
        auto& made = knobs_.emplace_back (Knob { std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow), nullptr, k.name });
        auto& s = *made.slider;
        s.setName (k.name);
        s.setTooltip (k.help);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxTextColourId, tw::colours::dim);
        addAndMakeVisible (s);
        made.attachment = std::make_unique<State::SliderAttachment> (p.state, k.id, s);
        auto* parameter = p.state.getParameter (k.id);
        s.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
        s.setBounds (cell (k.x, k.y).reduced (4, 0));
    }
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
        b.on->setBounds (b.area.getRight() - 38, b.area.getY() + 3, 34, 20); // narrow: LOUDER's title must fit beside it in one cell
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
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (title, b.withHeight (kTitle).withTrimmedLeft (10), juce::Justification::centredLeft);
    };
    for (const auto& b : boxes_)
        frame (b.area, b.title);
    g.setColour (text);
    g.setFont (juce::FontOptions (13.5f));
    for (const auto& k : knobs_)
    {
        const auto b = k.slider->getBounds();
        g.drawText (k.name, b.getX(), b.getY() + tw::knobDiameter (b.getWidth(), b.getHeight()) + tw::kKnobGap, b.getWidth(), tw::kKnobNameHeight,
            juce::Justification::centred);
    }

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
    g.drawFittedText ("Integrated: since playing started. A click here starts it again.", row (m.getHeight() - 44, 36), juce::Justification::centredLeft, 3);
}
