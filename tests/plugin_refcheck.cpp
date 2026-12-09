// Hosts the built Clarion.vst3 exactly as a DAW does (VST3 SDK hosting through JUCE),
// automates its parameters through the host interface at each reference event,
// processes in random block sizes and compares every output sample bit for bit.
//
//   plugin_refcheck <path/to/Clarion.vst3> <refs-dir> [case-name-substring]
#include <juce_audio_processors/juce_audio_processors.h>
#include "ClarionCore.h"

#include <random>

namespace {

const char* kParamNames[clarion::kNumParams] = {
    "Model", "Link A+B",
    "822 Lo Contour A", "822 Definition A", "822 Function A",
    "822 Lo Contour B", "822 Definition B", "822 Function B",
    "462 Lo Contour A", "462 Process A", "462 Function A",
    "462 Lo Contour B", "462 Process B", "462 Function B"};

bool readWav(const juce::File& f, std::vector<float>& L, std::vector<float>& R) {
    juce::MemoryBlock mb;
    if (!f.loadFileAsData(mb) || mb.getSize() < 44) return false;
    auto* b = static_cast<const char*>(mb.getData());
    size_t pos = 12;
    while (pos + 8 <= mb.getSize()) {
        uint32_t sz;
        std::memcpy(&sz, b + pos + 4, 4);
        if (std::memcmp(b + pos, "data", 4) == 0) {
            size_t n = sz / 8;
            L.resize(n); R.resize(n);
            for (size_t i = 0; i < n; ++i) {
                std::memcpy(&L[i], b + pos + 8 + i * 8, 4);
                std::memcpy(&R[i], b + pos + 8 + i * 8 + 4, 4);
            }
            return true;
        }
        pos += 8 + sz;
    }
    return false;
}

struct Event { long idx; double p[clarion::kNumParams]; };

}  // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::printf("usage: plugin_refcheck <Clarion.vst3> <refs> [filter]\n"); return 2; }
    juce::File plug(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    juce::File refs(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
    juce::String filter = argc > 3 ? argv[3] : "";

    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> types;
    fmt.findAllTypesForFile(types, plug.getFullPathName());
    if (types.isEmpty()) { std::printf("could not load %s\n", plug.getFullPathName().toRawUTF8()); return 2; }

    juce::AudioPluginFormatManager fm;
    fm.addFormat(new juce::VST3PluginFormat());
    std::mt19937 rng(777);
    std::uniform_int_distribution<int> blockDist(1, 2048);
    int pass = 0, fail = 0;
    juce::StringArray names;
    names.addLines(refs.getChildFile("cases.txt").loadFileAsString());
    for (auto& name : names) {
        if (name.isEmpty() || !name.contains(filter)) continue;
        auto dir = refs.getChildFile(name);
        double fs = 0; long n = 0, ledPeriod = 256;
        std::vector<Event> ev;
        juce::StringArray lines;
        lines.addLines(dir.getChildFile("case.txt").loadFileAsString());
        for (auto& ln : lines) {
            auto tok = juce::StringArray::fromTokens(ln, " ", "");
            if (tok.isEmpty()) continue;
            if (tok[0] == "fs") fs = tok[1].getDoubleValue();
            else if (tok[0] == "n") n = tok[1].getLargeIntValue();
            else if (tok[0] == "led_period") ledPeriod = tok[1].getLargeIntValue();
            else if (tok[0] == "event") {
                Event e; e.idx = tok[1].getLargeIntValue();
                for (int k = 0; k < clarion::kNumParams; ++k) e.p[k] = std::strtod(tok[2 + k].toRawUTF8(), nullptr);
                ev.push_back(e);
            }
        }
        std::vector<float> inL, inR, refL, refR;
        readWav(dir.getChildFile("in.wav"), inL, inR);
        readWav(dir.getChildFile("out.wav"), refL, refR);

        juce::String err;
        auto inst = fm.createPluginInstance(*types[0], fs, 2048, err);
        if (inst == nullptr) { std::printf("instance failed: %s\n", err.toRawUTF8()); return 2; }
        auto layout = inst->getBusesLayout();
        inst->setPlayConfigDetails(2, 2, fs, 2048);
        juce::AudioProcessorParameter* prm[clarion::kNumParams] = {};
        for (auto* p : inst->getParameters())
            for (int k = 0; k < clarion::kNumParams; ++k)
                if (p->getName(64) == kParamNames[k]) prm[k] = p;
        for (int k = 0; k < clarion::kNumParams; ++k)
            if (!prm[k]) { std::printf("parameter %s not found\n", kParamNames[k]); return 2; }
        // load the first event's settings before prepare: the plugin starts from them with no ramps
        for (int k = 0; k < clarion::kNumParams; ++k) prm[k]->setValue((float) ev[0].p[k]);
        inst->prepareToPlay(fs, 2048);

        juce::AudioBuffer<float> buf(2, 2048);
        juce::MidiBuffer midi;
        size_t ei = 0;
        long i = 0;
        bool ok = true;
        juce::String why;
        while (i < n && ok) {
            while (ei < ev.size() && ev[ei].idx == i) {
                for (int k = 0; k < clarion::kNumParams; ++k) prm[k]->setValue((float) ev[ei].p[k]);
                ++ei;
            }
            long end = i + blockDist(rng);
            if (end > n) end = n;
            if (ei < ev.size() && ev[ei].idx < end) end = ev[ei].idx;
            int bs = (int) (end - i);
            buf.setSize(2, bs, false, false, true);
            for (int s = 0; s < bs; ++s) {
                buf.setSample(0, s, inL[(size_t) (i + s)]);
                buf.setSample(1, s, inR[(size_t) (i + s)]);
            }
            inst->processBlock(buf, midi);
            for (int s = 0; s < bs && ok; ++s) {
                float a = buf.getSample(0, s), b = buf.getSample(1, s);
                if (std::memcmp(&a, &refL[(size_t) (i + s)], 4) || std::memcmp(&b, &refR[(size_t) (i + s)], 4)) {
                    ok = false;
                    why << "sample " << (int) (i + s) << ": got " << a << ", " << b << " want "
                        << refL[(size_t) (i + s)] << ", " << refR[(size_t) (i + s)];
                }
            }
            i = end;
        }
        inst->releaseResources();
        if (ok) ++pass;
        else { ++fail; std::printf("FAIL %s: %s\n", name.toRawUTF8(), why.toRawUTF8()); }
        juce::ignoreUnused(layout, ledPeriod);
    }
    std::printf("%d/%d reference cases bit-exact through the hosted VST3\n", pass, pass + fail);
    return fail ? 1 : 0;
}
