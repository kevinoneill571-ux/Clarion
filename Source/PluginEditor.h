#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class ClarionLookAndFeel : public juce::LookAndFeel_V4 {
public:
    ClarionLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
};

class ClarionEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ClarionEditor(ClarionProcessor&);
    ~ClarionEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setModel(int m);
    void layoutChannel(int model, int c, juce::Rectangle<int> r);

    struct Knob {
        juce::Slider s;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
        juce::String label, lo, hi;
    };
    struct Func {
        juce::TextButton b;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> a;
    };

    ClarionProcessor& proc;
    ClarionLookAndFeel lnf;
    juce::TextButton modelBtn[2];
    juce::ToggleButton linkBtn{"LINK A+B"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkAtt;
    Knob lo[2][2], amt[2][2];     // [model][channel]
    Func func[2][2];
    int shownModel = -1;
    int leds[2]{0, 0};
    bool linked = true;
    juce::Rectangle<int> face, chanArea[2];
    // LED positions filled in by resized()
    juce::Rectangle<float> ledRect[2][2][8];   // [model][channel][led]
};
