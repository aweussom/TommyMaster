// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"

#include <LookAndFeel.h>

class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override; // a click on the meters starts the integrated reading again

private:
    using State = juce::AudioProcessorValueTreeState;
    struct Box // a section: its title, its switch, its knobs
    {
        const char* title;
        juce::Rectangle<int> area;
        std::unique_ptr<juce::ToggleButton> on;
        std::unique_ptr<State::ButtonAttachment> onAttachment;
    };
    struct Knob
    {
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<State::SliderAttachment> attachment;
        const char* name;
        bool named = true; // its name drawn under it (not the small Q bars)
    };
    void timerCallback() override;
    juce::Rectangle<int> meterArea() const;
    void paintCurve (juce::Graphics&) const; // the parametric EQ's response

    PluginProcessor& processor_;
    tw::LookAndFeel look_;
    std::vector<Box> boxes_;
    std::vector<Knob> knobs_;
    PluginProcessor::Reading shown_;
    juce::ComboBox presets_; // the factory presets, top right
    juce::TooltipWindow tips_ { this };
    std::array<juce::TextButton, 2> peqTypes_;            // bands 1 and 4: shelf or bell
    std::array<std::unique_ptr<State::ButtonAttachment>, 2> peqTypeAttachments_;
    fx::ParamEq::Settings shownPeq_ {};
    float shownLowCut_ = 20;
    bool shownOn_ = false;
};
