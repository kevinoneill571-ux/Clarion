#include "PluginEditor.h"

using namespace clarion;

namespace {
const juce::Colour kFace(0xff141518), kFace2(0xff1d1f23), kInk(0xffd9dbde), kDim(0xff8b9098),
    kRed(0xffe0453c), kAmber(0xffe8a33a), kYellow(0xffe9d23f), kGreen(0xff45c46a), kOff(0xff2a2d33);

const int W = 960, H = 340, HEADER = 58;

// LED indices
enum { L822_RED, L822_AMBER, L822_GREEN, L822_CLIP, L_IN, L_OUT };
enum { L462_M20 = 0, L462_M12, L462_M6, L462_0, L462_CLIP = 6 };   // 4,5 are L_IN, L_OUT

void drawLed(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool on) {
    if (on) {
        g.setColour(c.withAlpha(0.35f));
        g.fillEllipse(r.expanded(4.0f));
    }
    g.setColour(on ? c : kOff);
    g.fillEllipse(r);
    g.setColour(juce::Colours::white.withAlpha(on ? 0.45f : 0.08f));
    g.fillEllipse(r.reduced(r.getWidth() * 0.3f).translated(-1.0f, -1.0f));
}

void label(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, float size = 11.0f,
           juce::Colour c = kInk, juce::Justification j = juce::Justification::centred) {
    g.setColour(c);
    g.setFont(juce::FontOptions(size, juce::Font::bold));
    g.drawFittedText(s, r, j, 1);
}
}  // namespace

// ------------------------------------------------------------------ look and feel
ClarionLookAndFeel::ClarionLookAndFeel() {
    setColour(juce::Slider::textBoxTextColourId, kInk);
}

void ClarionLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start,
                                          float end, juce::Slider& s) {
    auto r = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(10.0f);
    float d = juce::jmin(r.getWidth(), r.getHeight());
    auto knob = r.withSizeKeepingCentre(d, d);
    auto c = knob.getCentre();
    // scale dots, 0..10 like the front panel
    for (int i = 0; i <= 10; ++i) {
        float a = start + (end - start) * (float) i / 10.0f;
        float rr = d * 0.5f + 7.0f;
        float sz = (i == 0 || i == 5 || i == 10) ? 3.2f : 2.2f;
        g.setColour(kInk.withAlpha(s.isEnabled() ? 0.85f : 0.3f));
        g.fillEllipse(c.x + rr * std::sin(a) - sz / 2, c.y - rr * std::cos(a) - sz / 2, sz, sz);
    }
    // knurled black cap
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3d43), c.x, knob.getY(), juce::Colour(0xff050506),
                                           c.x, knob.getBottom(), false));
    g.fillEllipse(knob);
    g.setColour(juce::Colour(0xff000000));
    g.drawEllipse(knob, 1.5f);
    auto inner = knob.reduced(d * 0.12f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b2e33), c.x, inner.getY(), juce::Colour(0xff111214),
                                           c.x, inner.getBottom(), false));
    g.fillEllipse(inner);
    // pointer
    float a = start + (end - start) * pos;
    juce::Path p;
    p.addRoundedRectangle(-1.8f, -d * 0.5f + 3.0f, 3.6f, d * 0.36f, 1.5f);
    g.setColour(s.isEnabled() ? juce::Colours::white : kDim);
    g.fillPath(p, juce::AffineTransform::rotation(a).translated(c));
}

void ClarionLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over,
                                              bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(1.0f);
    bool on = b.getToggleState();
    auto top = on ? juce::Colour(0xff3d4148) : juce::Colour(0xff2a2d32);
    if (over) top = top.brighter(0.08f);
    if (down) top = top.darker(0.2f);
    g.setGradientFill(juce::ColourGradient(top, 0, r.getY(), top.darker(0.5f), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(r, 3.0f, 1.2f);
    if (b.getProperties()["seg"]) {   // model selector: lit underline when selected
        g.setColour(on ? kAmber : kOff);
        g.fillRect(r.removeFromBottom(3.0f).reduced(8.0f, 0.0f));
    }
}

void ClarionLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    g.setColour(b.isEnabled() ? (b.getToggleState() || !b.getProperties()["seg"] ? kInk : kDim) : kDim.darker());
    g.setFont(juce::FontOptions(b.getProperties()["seg"] ? 17.0f : 10.0f, juce::Font::bold));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1);
}

void ClarionLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) {
    auto r = b.getLocalBounds().toFloat();
    auto box = r.removeFromLeft(r.getHeight()).reduced(5.0f);
    drawLed(g, box.withSizeKeepingCentre(10.0f, 10.0f), kAmber, b.getToggleState());
    g.setColour(over ? kInk : kInk.withAlpha(0.85f));
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawFittedText(b.getButtonText(), r.toNearestInt(), juce::Justification::centredLeft, 1);
}

// ------------------------------------------------------------------ editor
ClarionEditor::ClarionEditor(ClarionProcessor& p) : AudioProcessorEditor(p), proc(p) {
    setLookAndFeel(&lnf);
    const char* names[2] = {"822", "462"};
    for (int m = 0; m < 2; ++m) {
        auto& b = modelBtn[m];
        b.setButtonText(names[m]);
        b.getProperties().set("seg", true);
        b.setClickingTogglesState(false);
        b.onClick = [this, m] { setModel(m); };
        b.setTooltip(m == 0 ? "822: three-band phase alignment with the Definition detector"
                            : "462: single-detector harmonic maximizer with Process and Lo Contour");
        addAndMakeVisible(b);
    }
    addAndMakeVisible(linkBtn);
    linkAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, kParamIds[pLink], linkBtn);

    for (int m = 0; m < 2; ++m)
        for (int c = 0; c < 2; ++c) {
            int base = m == 0 ? pLo822A : pLo462A;
            int off = c * 3;
            auto setup = [&](Knob& k, int pid, const char* lab, const char* l0, const char* l1) {
                k.s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
                k.s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
                k.s.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                        juce::MathConstants<float>::pi * 2.75f, true);
                k.s.setDoubleClickReturnValue(true, 0.5);
                k.s.setPopupDisplayEnabled(true, true, this);
                k.label = lab; k.lo = l0; k.hi = l1;
                k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, kParamIds[pid], k.s);
                addChildComponent(k.s);
            };
            setup(lo[m][c], base + off, "LO CONTOUR", "-", "+");
            setup(amt[m][c], base + off + 1, m == 0 ? "DEFINITION" : "PROCESS", "MIN", "MAX");
            auto& f = func[m][c].b;
            f.setButtonText("FUNCTION");
            f.setClickingTogglesState(true);
            f.setTooltip("In: processed.  Out: hard-wire bypass.");
            func[m][c].a = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                p.apvts, kParamIds[base + off + 2], f);
            addChildComponent(f);
        }
    setSize(W, H);
    timerCallback();
    startTimerHz(30);
}

ClarionEditor::~ClarionEditor() { setLookAndFeel(nullptr); }

void ClarionEditor::setModel(int m) {
    if (auto* prm = proc.apvts.getParameter(kParamIds[pModel])) {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost(prm->convertTo0to1((float) m));
        prm->endChangeGesture();
    }
}

void ClarionEditor::timerCallback() {
    int m = proc.apvts.getRawParameterValue(kParamIds[pModel])->load() >= 0.5f ? 1 : 0;
    bool lk = proc.apvts.getRawParameterValue(kParamIds[pLink])->load() >= 0.5f;
    if (m != shownModel || lk != linked) {
        shownModel = m;
        linked = lk;
        for (int mm = 0; mm < 2; ++mm) {
            modelBtn[mm].setToggleState(mm == m, juce::dontSendNotification);
            for (int c = 0; c < 2; ++c) {
                bool vis = mm == m, en = c == 0 || !linked;
                for (juce::Component* comp : {(juce::Component*) &lo[mm][c].s, (juce::Component*) &amt[mm][c].s,
                                              (juce::Component*) &func[mm][c].b}) {
                    comp->setVisible(vis);
                    comp->setEnabled(en);
                    comp->setAlpha(en ? 1.0f : 0.35f);
                }
            }
        }
        resized();
        repaint();
    }
    int l0 = proc.ledBits[0].load(), l1 = proc.ledBits[1].load();
    if (proc.audibleModel.load() != shownModel) l0 = l1 = 0;   // during the model change fade
    if (l0 != leds[0] || l1 != leds[1]) {
        leds[0] = l0; leds[1] = l1;
        repaint(face);
    }
}

void ClarionEditor::resized() {
    auto r = getLocalBounds();
    auto head = r.removeFromTop(HEADER).reduced(16, 11);
    auto seg = head.withSizeKeepingCentre(220, 36);
    modelBtn[0].setBounds(seg.removeFromLeft(110));
    modelBtn[1].setBounds(seg);
    linkBtn.setBounds(head.removeFromRight(120).withSizeKeepingCentre(120, 26));
    face = r.reduced(12, 10);
    auto inner = face.reduced(46, 18);
    chanArea[0] = inner.removeFromLeft(inner.getWidth() / 2).reduced(10, 0);
    chanArea[1] = inner.reduced(10, 0);
    for (int m = 0; m < 2; ++m)
        for (int c = 0; c < 2; ++c) layoutChannel(m, c, chanArea[c]);
}

void ClarionEditor::layoutChannel(int m, int c, juce::Rectangle<int> r) {
    r.removeFromTop(26);                       // channel title
    auto body = r.removeFromTop(190);
    const float led = 11.0f;
    auto& lr = ledRect[m][c];
    if (m == 0) {
        // [LO CONTOUR] [DEFINITION] [hi-contour stack + clip] [FUNCTION]
        lo[m][c].s.setBounds(body.removeFromLeft(110).withSizeKeepingCentre(104, 104).translated(0, -12));
        amt[m][c].s.setBounds(body.removeFromLeft(110).withSizeKeepingCentre(104, 104).translated(0, -12));
        auto stack = body.removeFromLeft(80).toFloat();
        float x = stack.getCentreX() - led / 2, y0 = stack.getY() + 30;
        lr[L822_CLIP] = {x, y0, led, led};
        lr[L822_GREEN] = {x, y0 + 34, led, led};
        lr[L822_AMBER] = {x, y0 + 58, led, led};
        lr[L822_RED] = {x, y0 + 82, led, led};
        auto fn = body.toFloat();
        func[m][c].b.setBounds(body.withSizeKeepingCentre(78, 34).translated(0, 18));
        lr[L_IN] = {fn.getCentreX() - 26 - led / 2, fn.getCentreY() - 22, led, led};
        lr[L_OUT] = {fn.getCentreX() + 26 - led / 2, fn.getCentreY() - 22, led, led};
    } else {
        // [meter row] [LO CONTOUR] [PROCESS] [FUNCTION]
        auto meter = body.removeFromLeft(106).toFloat();
        float y = meter.getY() + 62;
        for (int i = 0; i < 5; ++i) {   // CLIP 0 -6 -12 -20, left to right as on the 462 channel A
            int idx = i == 0 ? L462_CLIP : (L462_0 - (i - 1));
            lr[idx] = {meter.getX() + 6 + i * 21.0f, y, led, led};
        }
        lo[m][c].s.setBounds(body.removeFromLeft(104).withSizeKeepingCentre(100, 100).translated(0, -12));
        amt[m][c].s.setBounds(body.removeFromLeft(104).withSizeKeepingCentre(100, 100).translated(0, -12));
        body.removeFromLeft(8);
        auto fn = body.toFloat();
        func[m][c].b.setBounds(body.withSizeKeepingCentre(74, 34).translated(0, 18));
        lr[L_IN] = {fn.getCentreX() - 24 - led / 2, fn.getCentreY() - 22, led, led};
        lr[L_OUT] = {fn.getCentreX() + 24 - led / 2, fn.getCentreY() - 22, led, led};
    }
}

void ClarionEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff0b0c0e));
    // header
    auto head = getLocalBounds().removeFromTop(HEADER).reduced(18, 0);
    label(g, "CLARION", head.removeFromLeft(200).withTrimmedTop(8).withHeight(26), 22.0f, kInk,
          juce::Justification::centredLeft);
    label(g, "harmonic phase realigner", getLocalBounds().removeFromTop(HEADER).reduced(18, 0).withTrimmedTop(32)
                                              .withHeight(16).withWidth(200),
          10.0f, kDim, juce::Justification::centredLeft);
    // faceplate
    auto f = face.toFloat();
    g.setGradientFill(juce::ColourGradient(kFace2, 0, f.getY(), kFace, 0, f.getBottom(), false));
    g.fillRoundedRectangle(f, 6.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(f, 6.0f, 2.0f);
    for (auto pt : {f.getTopLeft() + juce::Point<float>(22, 22), f.getBottomLeft() + juce::Point<float>(22, -22),
                    f.getTopRight() + juce::Point<float>(-22, 22), f.getBottomRight() + juce::Point<float>(-22, -22)}) {
        g.setColour(juce::Colour(0xff050506));
        g.fillEllipse(juce::Rectangle<float>(14, 9).withCentre(pt));
        g.setColour(juce::Colour(0xff2e3136));
        g.drawEllipse(juce::Rectangle<float>(14, 9).withCentre(pt), 1.0f);
    }
    int m = shownModel < 0 ? 0 : shownModel;
    label(g, m == 0 ? juce::String::fromUTF8("TYPE 822  \u00b7  THREE-BAND PHASE ALIGNER") : juce::String::fromUTF8("TYPE 462  \u00b7  HARMONIC MAXIMIZER"),
          face.withTrimmedTop(face.getHeight() - 26).withTrimmedBottom(8), 10.0f, kDim);
    g.setColour(kDim.withAlpha(0.35f));
    g.drawVerticalLine(chanArea[1].getX() - 10, (float) chanArea[1].getY() + 4, (float) chanArea[1].getBottom() - 30);

    for (int c = 0; c < 2; ++c) {
        auto r = chanArea[c];
        bool dimB = c == 1 && linked;
        label(g, c == 0 ? (linked ? "CHANNEL A + B" : "CHANNEL A") : (linked ? "CHANNEL B  (LINKED TO A)" : "CHANNEL B"),
              r.withHeight(22), 11.0f, dimB ? kDim.darker() : kDim, juce::Justification::centredLeft);
        // knob captions
        for (Knob* k : {&lo[m][c], &amt[m][c]}) {
            auto b = k->s.getBounds();
            auto cap = b.withY(b.getBottom() + 2).withHeight(16).expanded(10, 0);
            label(g, k->label, cap, 10.5f, dimB ? kDim.darker() : kInk);
            label(g, k->lo, juce::Rectangle<int>(b.getX() - 4, b.getBottom() - 16, 26, 14), 9.5f, kDim);
            label(g, k->hi, juce::Rectangle<int>(b.getRight() - 22, b.getBottom() - 16, 26, 14), 9.5f, kDim);
        }
        int bits = (proc.numActiveChannels.load() < 2 && c == 1) ? 0 : leds[c];
        auto& lr = ledRect[m][c];
        auto small = [&](juce::Rectangle<float> rr, const char* t, bool below = false) {
            auto tr = below ? rr.withY(rr.getBottom() + 3).withHeight(12) : rr.withX(rr.getRight() + 6).withWidth(40);
            label(g, t, (below ? tr.expanded(14, 0) : tr).toNearestInt(), 9.5f, kDim,
                  below ? juce::Justification::centred : juce::Justification::centredLeft);
        };
        if (m == 0) {
            drawLed(g, lr[L822_CLIP], kRed, bits & 32);
            drawLed(g, lr[L822_GREEN], kGreen, bits & 16);
            drawLed(g, lr[L822_AMBER], kAmber, bits & 8);
            drawLed(g, lr[L822_RED], kRed, bits & 4);
            small(lr[L822_CLIP], "CLIP");
            small(lr[L822_GREEN], "+");
            small(lr[L822_AMBER], "0");
            small(lr[L822_RED], "-");
            label(g, "HI CONTOUR", lr[L822_RED].toNearestInt().withY((int) lr[L822_RED].getBottom() + 14)
                                       .withHeight(14).expanded(40, 0), 9.5f, kInk);
            drawLed(g, lr[L_IN], kGreen, bits & 1);
            drawLed(g, lr[L_OUT], kAmber, bits & 2);
            small(lr[L_IN], "IN", true);
            small(lr[L_OUT], "OUT", true);
        } else {
            drawLed(g, lr[L462_CLIP], kRed, bits & 64);
            drawLed(g, lr[L462_0], kGreen, bits & 32);
            drawLed(g, lr[L462_M6], kGreen, bits & 16);
            drawLed(g, lr[L462_M12], kYellow, bits & 8);
            drawLed(g, lr[L462_M20], kYellow, bits & 4);
            small(lr[L462_CLIP], "CLIP", true);
            small(lr[L462_0], "0", true);
            small(lr[L462_M6], "-6", true);
            small(lr[L462_M12], "-12", true);
            small(lr[L462_M20], "-20", true);
            label(g, "OUTPUT dBu", lr[L462_CLIP].toNearestInt().withY((int) lr[L462_CLIP].getBottom() + 22)
                                      .withHeight(14).withWidth(110).translated(-6, 0), 9.5f, kInk);
            drawLed(g, lr[L_IN], kGreen, bits & 1);
            drawLed(g, lr[L_OUT], kYellow, bits & 2);
            small(lr[L_IN], "ON", true);
            small(lr[L_OUT], "OFF", true);
        }
    }
}
