#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout AcidBassProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "wave", 1 }, "Waveform", juce::StringArray { "SAW", "SQR" }, 0));
    l.add (std::make_unique<F> (juce::ParameterID { "tune", 1 }, "Tune",    R (-12.f, 12.f, .01f), 0.f));
    l.add (std::make_unique<F> (juce::ParameterID { "cut", 1 },  "Cutoff",  R (5.f, 100.f, .1f), 35.f));
    l.add (std::make_unique<F> (juce::ParameterID { "res", 1 },  "Reso",    R (0.f, 90.f, .1f), 45.f));
    l.add (std::make_unique<F> (juce::ParameterID { "env", 1 },  "Env Mod", R (1.f, 100.f, .1f), 75.f));
    l.add (std::make_unique<F> (juce::ParameterID { "dec", 1 },  "Decay",   R (10.f, 70.f, .1f), 40.f));
    l.add (std::make_unique<F> (juce::ParameterID { "acc", 1 },  "Accent",  R (10.f, 60.f, .1f), 40.f));
    l.add (std::make_unique<F> (juce::ParameterID { "vol", 1 },  "Volume",  R (0.f, 100.f, .1f), 50.f));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "dist", 1 }, "Distortion", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "dly", 1 }, "Delay", false));
    return l;
}

AcidBassProcessor::AcidBassProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pWave = apvts.getRawParameterValue ("wave"); pTune = apvts.getRawParameterValue ("tune"); pCut = apvts.getRawParameterValue ("cut");
    pRes = apvts.getRawParameterValue ("res"); pEnv = apvts.getRawParameterValue ("env"); pDec = apvts.getRawParameterValue ("dec");
    pAcc = apvts.getRawParameterValue ("acc"); pVol = apvts.getRawParameterValue ("vol"); pDist = apvts.getRawParameterValue ("dist");
    pDly = apvts.getRawParameterValue ("dly");
    held.reserve (32);
    engine.prepare (44100, 512);
}

void AcidBassProcessor::prepareToPlay (double sr, int block)
{
    engine.prepare (sr, std::max (block, 1) + 8);
    held.clear(); ccAccent = ccSlide = false;
}

bool AcidBassProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void AcidBassProcessor::noteOn (int n, int vel)
{
    const bool wasHeld = ! held.empty();
    held.erase (std::remove (held.begin(), held.end(), n), held.end());
    held.push_back (n);
    const bool accent = ccAccent || vel >= 127;        // CC16 がON、またはベロシティ127
    const bool slide = ccSlide && wasHeld;             // CC65 がON、かつ前の音がまだ鳴っている
    engine.noteOn (n, accent, slide);
    if (accent) lampAccent.store (true);
    if (slide) lampSlide.store (true);
}

void AcidBassProcessor::noteOff (int n)
{
    const bool wasTop = ! held.empty() && held.back() == n;
    held.erase (std::remove (held.begin(), held.end(), n), held.end());
    if (held.empty()) engine.gateOff();
    else if (wasTop) engine.glideTo (held.back());     // 押さえたままの前の音に戻る（鳴らし直さない）
}

void AcidBassProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buf.getNumSamples();
    buf.clear();

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) if (*bpm > 20.0) hostBpm = *bpm;

    AcidEngine::Params p;
    p.square = *pWave > .5f; p.tune = *pTune; p.cut = *pCut; p.res = *pRes; p.env = *pEnv; p.dec = *pDec; p.acc = *pAcc;
    p.vol = *pVol; p.dist = *pDist > .5f; p.dly = *pDly > .5f; p.bpm = hostBpm;
    engine.setParams (p);

    float* L = buf.getWritePointer (0);
    int pos = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int t = juce::jlimit (0, n, meta.samplePosition);
        if (t > pos) { engine.process (L + pos, t - pos); pos = t; }
        if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff()) noteOff (m.getNoteNumber());
        else if (m.isController())
        {
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            if (cc == kCcAccent) ccAccent = v >= 64;
            else if (cc == kCcSlide) ccSlide = v >= 64;
            else if (cc == 123 || cc == 120) { held.clear(); engine.gateOff(); }
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { held.clear(); engine.gateOff(); }
    }
    if (pos < n) engine.process (L + pos, n - pos);
    if (buf.getNumChannels() > 1) buf.copyFrom (1, 0, buf, 0, 0, n);
}

void AcidBassProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void AcidBassProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* AcidBassProcessor::createEditor() { return new AcidBassEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AcidBassProcessor(); }
