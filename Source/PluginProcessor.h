#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "ClarionCore.h"

class ClarionProcessor : public juce::AudioProcessor {
public:
    ClarionProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // UI read-outs, written at the end of every block
    std::atomic<int> ledBits[2]{0, 0};
    std::atomic<int> audibleModel{0};
    std::atomic<int> numActiveChannels{2};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParams(double* p) const;

    clarion::Processor core;
    std::array<juce::RangedAudioParameter*, clarion::kNumParams> params{};
    double lastParams[clarion::kNumParams]{};
    bool needStart = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClarionProcessor)
};
