#pragma once
#include "Modulation.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "SpectralEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>

class SpectralFusionAudioProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    SpectralFusionAudioProcessor();
    ~SpectralFusionAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SpectralFusion"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return (double) engine.latency() / sampleRateHz; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // stato completo = parametri APVTS + matrice di modulazione + forme LFO
    juce::ValueTree captureState();
    void restoreState (const juce::ValueTree& tree);
    void resetToDefaults();
    void setParamReal (const juce::String& id, float realValue);

    juce::AudioProcessorValueTreeState apvts;
    sf::ModEngine mod;
    sf::SpectralEngine engine;
    PresetManager presets;
    juce::ChangeBroadcaster modelChanged; // notifica l'editor quando cambia modulazione/LFO/preset

private:
    void handleAsyncUpdate() override { setLatencySamples (engine.latency()); }

    struct FP { juce::RangedAudioParameter* p = nullptr; std::atomic<float>* raw = nullptr; };
    struct LfoRaw { std::atomic<float>*mode, *div, *hz, *trig, *bi; };
    FP fp[sf::params::kNumFloat];
    LfoRaw lfoRaw[sf::params::numLFOs] {};
    std::atomic<float>*rFft, *rEngine, *rLimiter, *rMode, *rFold, *rCurve, *rScale, *rKey, *rLow;

    static constexpr int dryMask = 8191;
    std::array<std::vector<float>, 2> dryBuf;
    int dryW = 0;
    juce::SmoothedValue<float> mixSm, gainSm;
    double sampleRateHz = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectralFusionAudioProcessor)
};
