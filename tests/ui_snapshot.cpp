// Renders the editor for both models (with live LEDs) to PNGs:  ui_snapshot <out-dir>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "docs"));
    out.createDirectory();
    for (int model = 0; model < 2; ++model) {
        ClarionProcessor p;
        p.setPlayConfigDetails(2, 2, 48000.0, 512);
        p.apvts.getParameter("model")->setValueNotifyingHost((float) model);
        p.apvts.getParameter("link")->setValueNotifyingHost(0.0f);
        p.apvts.getParameter(model ? "proc462A" : "def822A")->setValueNotifyingHost(0.7f);
        p.apvts.getParameter(model ? "in462B" : "in822B")->setValueNotifyingHost(0.0f);
        p.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> b(2, 512);
        juce::MidiBuffer m;
        for (int k = 0; k < 200; ++k) {
            for (int i = 0; i < 512; ++i) {
                double t = (k * 512 + i) / 48000.0;
                b.setSample(0, i, (float) (0.2 * std::sin(2 * juce::MathConstants<double>::pi * 400 * t)));
                b.setSample(1, i, (float) (0.05 * std::sin(2 * juce::MathConstants<double>::pi * 6000 * t)));
            }
            p.processBlock(b, m);
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
        ed->setVisible(true);
        juce::Image img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
        juce::FileOutputStream os(out.getChildFile(model ? "ui-462.png" : "ui-822.png"));
        os.setPosition(0); os.truncate();
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    return 0;
}
