#include "PluginEditor.h"

namespace
{
constexpr int kKnobW = 82, kMargin = 12, kTop = 50, kCapH = 14, kKnobH = 92;
const juce::Colour kOrange (0xffff5a1f);
}

void AcidBassEditor::addKnob (const char* id, const char* caption, const char* suffix, int decimals)
{
    auto k = std::make_unique<Knob>();
    k->caption = caption;
    auto& s = k->s;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    s.setTextValueSuffix (suffix);
    s.setNumDecimalPlacesToDisplay (decimals);
    s.setColour (juce::Slider::rotarySliderFillColourId, kOrange);
    s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k->att = std::make_unique<SA> (proc.apvts, id, s);
    addAndMakeVisible (s);
    knobs.push_back (std::move (k));
}

AcidBassEditor::AcidBassEditor (AcidBassProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    addKnob ("tune", "TUNE", " st", 1);
    addKnob ("cut", "CUTOFF", "", 0);
    addKnob ("res", "RESO", "", 0);
    addKnob ("env", "ENV MOD", "", 0);
    addKnob ("dec", "DECAY", "", 0);
    addKnob ("acc", "ACCENT", "", 0);
    addKnob ("vol", "VOLUME", "", 0);

    // 波形ボタン（押すたびに SAW / SQR が切り替わる）
    auto* wp = proc.apvts.getParameter ("wave");
    waveParam = std::make_unique<juce::ParameterAttachment> (*wp, [this] (float v) { wave.setButtonText (v > .5f ? "SQR" : "SAW"); });
    waveParam->sendInitialUpdate();
    wave.onClick = [this, wp] { waveParam->setValueAsCompleteGesture (wp->getValue() > .5f ? 0.f : 1.f); };
    for (auto* b : { &dist, &dly })
    {
        b->setClickingTogglesState (true);
        b->setColour (juce::TextButton::buttonOnColourId, kOrange);
    }
    distAtt = std::make_unique<BA> (proc.apvts, "dist", dist);
    dlyAtt = std::make_unique<BA> (proc.apvts, "dly", dly);
    addAndMakeVisible (wave); addAndMakeVisible (dist); addAndMakeVisible (dly);
    setSize (kMargin * 2 + kKnobW * 7 + 100, kTop + kCapH + kKnobH + 28);
    startTimer (60);
}

AcidBassEditor::~AcidBassEditor() { stopTimer(); }

void AcidBassEditor::timerCallback()
{
    const int oa = accLamp, os = sldLamp;
    if (proc.lampAccent.exchange (false)) accLamp = 4; else if (accLamp > 0) --accLamp;
    if (proc.lampSlide.exchange (false)) sldLamp = 4; else if (sldLamp > 0) --sldLamp;
    if ((oa > 0) != (accLamp > 0) || (os > 0) != (sldLamp > 0)) repaint (getWidth() - 140, 0, 140, kTop);
}

void AcidBassEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff262626));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.f, juce::Font::bold));
    g.drawText ("ACID BASS", kMargin, 8, 200, 28, juce::Justification::centredLeft);
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (11.f));
    for (size_t i = 0; i < knobs.size(); ++i)
        g.drawText (knobs[i]->caption, kMargin + (int) i * kKnobW, kTop, kKnobW, kCapH, juce::Justification::centred);
    // ACC / SLIDE ランプ（MIDIのCC16・CC65が効いたとき光る）
    const int x = getWidth() - 130;
    for (int k = 0; k < 2; ++k)
    {
        const bool on = k == 0 ? accLamp > 0 : sldLamp > 0;
        g.setColour (on ? kOrange : juce::Colour (0xff4a4a4a));
        g.fillEllipse ((float) x + k * 62.f, 14.f, 14.f, 14.f);
        g.setColour (juce::Colours::lightgrey);
        g.drawText (k == 0 ? "ACC" : "SLIDE", x + k * 62 + 17, 10, 44, 22, juce::Justification::centredLeft);
    }
}

void AcidBassEditor::resized()
{
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->s.setBounds (kMargin + (int) i * kKnobW + 4, kTop + kCapH, kKnobW - 8, kKnobH);
    const int bx = kMargin + 7 * kKnobW + 8;
    wave.setBounds (bx, kTop + kCapH + 4, 80, 24);
    dist.setBounds (bx, kTop + kCapH + 34, 80, 24);
    dly.setBounds (bx, kTop + kCapH + 64, 80, 24);
}
