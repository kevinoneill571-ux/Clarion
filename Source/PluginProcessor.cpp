#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace clarion;

namespace {
juce::String knobText(float v, int) { return juce::String(v * 10.0f, 1); }   // 0..10 panel scale
}

juce::AudioProcessorValueTreeState::ParameterLayout ClarionProcessor::createLayout() {
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> ps;
    auto knob = [&](int id, const String& name) {
        ps.push_back(std::make_unique<AudioParameterFloat>(
            ParameterID{kParamIds[id], 1}, name, NormalisableRange<float>(0.0f, 1.0f), (float) kDefaults[id],
            AudioParameterFloatAttributes().withStringFromValueFunction(knobText)));
    };
    auto sw = [&](int id, const String& name) {
        ps.push_back(std::make_unique<AudioParameterBool>(ParameterID{kParamIds[id], 1}, name, kDefaults[id] >= 0.5));
    };
    ps.push_back(std::make_unique<AudioParameterChoice>(ParameterID{kParamIds[pModel], 1}, "Model",
                                                        StringArray{"822", "462"}, 0));
    sw(pLink, "Link A+B");
    knob(pLo822A, "822 Lo Contour A");  knob(pDef822A, "822 Definition A");  sw(pIn822A, "822 Function A");
    knob(pLo822B, "822 Lo Contour B");  knob(pDef822B, "822 Definition B");  sw(pIn822B, "822 Function B");
    knob(pLo462A, "462 Lo Contour A");  knob(pProc462A, "462 Process A");    sw(pIn462A, "462 Function A");
    knob(pLo462B, "462 Lo Contour B");  knob(pProc462B, "462 Process B");    sw(pIn462B, "462 Function B");
    return {ps.begin(), ps.end()};
}

ClarionProcessor::ClarionProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Clarion", createLayout()) {
    for (int i = 0; i < kNumParams; ++i) params[(size_t) i] = apvts.getParameter(kParamIds[i]);
}

bool ClarionProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ClarionProcessor::readParams(double* p) const {
    // Parameters are 0..1 knobs, 0/1 switches and a 2-way choice: the plain value is the core's value.
    for (int i = 0; i < kNumParams; ++i)
        p[i] = (double) params[(size_t) i]->convertFrom0to1(params[(size_t) i]->getValue());
}

void ClarionProcessor::prepareToPlay(double sampleRate, int) {
    core.init(sampleRate, getTotalNumOutputChannels());
    needStart = true;
}

void ClarionProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int nch = juce::jmin(buffer.getNumChannels(), core.numChannels());
    const int n = buffer.getNumSamples();
    double p[kNumParams];
    readParams(p);
    if (needStart) {
        core.start(p);
        needStart = false;
        std::copy(p, p + kNumParams, lastParams);
    } else if (!std::equal(p, p + kNumParams, lastParams)) {
        core.setParams(p);
        std::copy(p, p + kNumParams, lastParams);
    }
    float* ch[2] = {buffer.getWritePointer(0), nch > 1 ? buffer.getWritePointer(1) : nullptr};
    double x[2] = {0.0, 0.0}, y[2] = {0.0, 0.0};
    for (int i = 0; i < n; ++i) {
        x[0] = (double) ch[0][i];
        if (nch > 1) x[1] = (double) ch[1][i];
        core.tick(x, y);
        ch[0][i] = (float) y[0];
        if (nch > 1) ch[1][i] = (float) y[1];
    }
    for (int c = nch; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, n);
    ledBits[0].store(core.leds(0), std::memory_order_relaxed);
    ledBits[1].store(nch > 1 ? core.leds(1) : 0, std::memory_order_relaxed);
    audibleModel.store(core.audibleModel(), std::memory_order_relaxed);
    numActiveChannels.store(nch, std::memory_order_relaxed);
}

void ClarionProcessor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, destData);
}

void ClarionProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            needStart = true;   // load settings with no ramps or fades, like power-on
        }
}

juce::AudioProcessorEditor* ClarionProcessor::createEditor() { return new ClarionEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ClarionProcessor(); }
