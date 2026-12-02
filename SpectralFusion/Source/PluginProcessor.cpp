#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace sf::params;

namespace
{
inline float softLimit (float x)
{
    constexpr float t = 0.89f;
    const float a = std::fabs (x);
    if (a <= t) return x;
    return std::copysign (t + (1.f - t) * std::tanh ((a - t) / (1.f - t)), x);
}
} // namespace

//==============================================================================
SpectralFusionAudioProcessor::SpectralFusionAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SpectralFusionState", createLayout()),
      presets (*this)
{
    for (int i = 0; i < kNumFloat; ++i)
    {
        fp[i].p = apvts.getParameter (floatDefs[i].id);
        fp[i].raw = apvts.getRawParameterValue (floatDefs[i].id);
    }
    rFft = apvts.getRawParameterValue ("fftSize");
    rEngine = apvts.getRawParameterValue ("engine");
    rLimiter = apvts.getRawParameterValue ("limiter");
    rMode = apvts.getRawParameterValue ("meldMode");
    rFold = apvts.getRawParameterValue ("meldFold");
    rCurve = apvts.getRawParameterValue ("emphCurve");
    rScale = apvts.getRawParameterValue ("scale");
    rKey = apvts.getRawParameterValue ("key");
    rLow = apvts.getRawParameterValue ("preserveLow");
    for (int i = 0; i < numLFOs; ++i)
        lfoRaw[i] = { apvts.getRawParameterValue (lfoParam (i, "mode")), apvts.getRawParameterValue (lfoParam (i, "div")),
                      apvts.getRawParameterValue (lfoParam (i, "hz")),   apvts.getRawParameterValue (lfoParam (i, "trig")),
                      apvts.getRawParameterValue (lfoParam (i, "bi")) };
    for (auto& d : dryBuf) d.assign (dryMask + 1, 0.f);
    engine.prepare (44100.0, 2, 1);
    presets.rescan();
}

bool SpectralFusionAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    if (in != out) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::stereo() && sc != juce::AudioChannelSet::mono()) return false;
    }
    return true;
}

void SpectralFusionAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateHz = sampleRate;
    engine.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), (int) std::lround (rFft->load()));
    for (auto& d : dryBuf) std::fill (d.begin(), d.end(), 0.f);
    dryW = 0;
    mixSm.reset (sampleRate, 0.02);
    gainSm.reset (sampleRate, 0.02);
    mixSm.setCurrentAndTargetValue (fp[sf::params::kMix].raw->load() * 0.01f);
    gainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (fp[sf::params::kOutGain].raw->load()));
    setLatencySamples (engine.latency());
}

//==============================================================================
void SpectralFusionAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    auto mainBus = getBusBuffer (buffer, true, 0);
    const int nch = juce::jmin (2, mainBus.getNumChannels());

    const bool scOn = getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled();
    auto scBus = scOn ? getBusBuffer (buffer, true, 1) : juce::AudioBuffer<float>();
    const int scCh = scOn ? scBus.getNumChannels() : 0;

    // cambio dimensione FFT: reset del motore, nuova latenza comunicata all'host sul message thread
    const int sizeIdx = (int) std::lround (rFft->load());
    if (sizeIdx != engine.sizeIndex())
    {
        engine.setSizeIndex (sizeIdx);
        for (auto& d : dryBuf) std::fill (d.begin(), d.end(), 0.f);
        triggerAsyncUpdate();
    }
    const int latency = engine.latency();

    // info dall'host (transport / BPM / PPQ)
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, havePpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; havePpq = true; }
            playing = pos->getIsPlaying();
        }

    const bool limiterOn = rLimiter->load() > 0.5f;
    sf::EngineParams ep;
    float lfoVals[numLFOs] {};

    int done = 0;
    while (done < n)
    {
        const int chunk = juce::jmin (32, n - done);
        const double chunkPpq = ppq + (playing ? (double) done / sampleRateHz * bpm / 60.0 : 0.0);

        // ---- LFO + matrice di modulazione (rate = 1 volta ogni 32 campioni)
        for (int i = 0; i < numLFOs; ++i)
        {
            lfoVals[i] = mod.lfos[i].process (chunk, sampleRateHz, bpm, playing, chunkPpq, havePpq,
                                              lfoRaw[i].mode->load() < 0.5f, (int) std::lround (lfoRaw[i].div->load()),
                                              lfoRaw[i].hz->load(), (int) std::lround (lfoRaw[i].trig->load()),
                                              lfoRaw[i].bi->load() > 0.5f);
            mod.lfoValue[i].store (lfoVals[i], std::memory_order_relaxed);
        }
        float off[kNumFloat] = {};
        for (auto& s : mod.slots)
        {
            const int l = s.lfo.load (std::memory_order_relaxed), p = s.param.load (std::memory_order_relaxed);
            if (l >= 0 && p >= 0 && p < kNumFloat) off[p] += s.depth.load (std::memory_order_relaxed) * lfoVals[l];
        }
        for (int i = 0; i < kNumFloat; ++i) mod.offset[i].store (off[i], std::memory_order_relaxed);

        auto val = [&] (int i)
        {
            const float raw = fp[i].raw->load();
            if (off[i] == 0.f) return raw;
            const float nrm = juce::jlimit (0.f, 1.f, fp[i].p->convertTo0to1 (raw) + off[i]);
            return fp[i].p->convertFrom0to1 (nrm);
        };

        ep.classic = rEngine->load() > 0.5f;
        ep.resynth = val (kResynth) * 0.01f;
        ep.meldMode = (int) std::lround (rMode->load());
        ep.meldX = val (kMeldX) * 0.01f;
        ep.meldY = val (kMeldY) * 0.01f;
        ep.meldFold = rFold->load() > 0.5f;
        ep.emphCurve = (int) std::lround (rCurve->load());
        ep.emphAmt = val (kEmphAmt) * 0.01f;
        ep.emphFocus = val (kEmphFocus) * 0.01f;
        ep.split = val (kSplit) * 0.01f;
        ep.shiftSt = val (kShiftSt);
        ep.shiftHz = val (kShiftHz);
        ep.comp = val (kComp) * 0.01f;
        ep.fBoostDb = val (kFBoost);
        ep.root = val (kRoot) * 0.01f;
        ep.color = val (kColor) * 0.01f;
        ep.scale = (int) std::lround (rScale->load());
        ep.key = (int) std::lround (rKey->load());
        ep.glideMs = val (kGlide);
        ep.lowCutHz = lowChoiceHz[juce::jlimit (0, 3, (int) std::lround (rLow->load()))];
        engine.setParams (ep);

        mixSm.setTargetValue (juce::jlimit (0.f, 1.f, val (kMix) * 0.01f));
        gainSm.setTargetValue (juce::Decibels::decibelsToGain (val (kOutGain)));

        for (int s = 0; s < chunk; ++s)
        {
            const int i = done + s;
            float in[2] = { 0.f, 0.f }, sc[2] = { 0.f, 0.f }, wet[2] = { 0.f, 0.f };
            for (int c = 0; c < nch; ++c)
            {
                in[c] = mainBus.getReadPointer (c)[i];
                if (scCh > 0) sc[c] = scBus.getReadPointer (juce::jmin (c, scCh - 1))[i];
            }
            engine.processSample (in, sc, wet);

            const float m = mixSm.getNextValue(), g = gainSm.getNextValue();
            for (int c = 0; c < nch; ++c)
            {
                auto& d = dryBuf[(size_t) c];
                d[(size_t) (dryW & dryMask)] = in[c];
                const float dry = d[(size_t) ((dryW - latency) & dryMask)]; // dry ritardato di N campioni = latenza esatta del wet
                float y = (dry * (1.f - m) + wet[c] * m) * g;
                if (limiterOn) y = softLimit (y);
                mainBus.getWritePointer (c)[i] = y;
            }
            dryW = (dryW + 1) & dryMask;
        }
        done += chunk;
    }
}

//==============================================================================
juce::AudioProcessorEditor* SpectralFusionAudioProcessor::createEditor() { return new SpectralFusionAudioProcessorEditor (*this); }

juce::ValueTree SpectralFusionAudioProcessor::captureState()
{
    auto s = apvts.copyState();
    while (true)
    {
        auto old = s.getChildWithName ("MOD");
        if (! old.isValid()) break;
        s.removeChild (old, nullptr);
    }
    s.appendChild (mod.toTree(), nullptr);
    return s;
}

void SpectralFusionAudioProcessor::restoreState (const juce::ValueTree& t)
{
    if (! t.isValid() || ! t.hasType (apvts.state.getType())) return;
    apvts.replaceState (t);
    mod.fromTree (t.getChildWithName ("MOD"));
    modelChanged.sendChangeMessage();
}

void SpectralFusionAudioProcessor::resetToDefaults()
{
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p)) r->setValueNotifyingHost (r->getDefaultValue());
    mod.clear();
    mod.resetShapes();
    modelChanged.sendChangeMessage();
}

void SpectralFusionAudioProcessor::setParamReal (const juce::String& id, float real)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (real));
}

void SpectralFusionAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = captureState().createXml()) copyXmlToBinary (*xml, dest);
}

void SpectralFusionAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) restoreState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpectralFusionAudioProcessor(); }
