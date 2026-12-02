#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace sf::params
{
// ---------------------------------------------------------------- liste di scelta
inline const juce::StringArray fftChoices { "1024", "2048", "4096" };
inline const juce::StringArray engineChoices { "Modern", "Classic" };
inline const juce::StringArray meldModes { "Envelope", "Cross Synth", "Spectral Gate", "Spectral Max", "Spectral Min",
                                           "Ducking", "Phase Swap", "Spectral Add", "Band Vocoder", "Harmonic Mask" };
inline const juce::StringArray curveChoices { "Linear", "Exponential", "Logarithmic", "Bell", "High-Shelf" };
inline const juce::StringArray scaleChoices { "Chromatic", "Major", "Natural Minor", "Harmonic Minor", "Dorian" };
inline const juce::StringArray keyChoices { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline const juce::StringArray lowChoices { "Off", "60 Hz", "100 Hz", "150 Hz" };
inline constexpr float lowChoiceHz[4] = { 0.f, 60.f, 100.f, 150.f };
inline const juce::StringArray categories { "Bass", "Vocals", "Synths", "Drums", "FX", "User" };

inline const juce::StringArray lfoRateModes { "Sync", "Free" };
inline const juce::StringArray lfoTrigModes { "Free", "Retrigger", "One-Shot" };
inline const juce::StringArray lfoSyncDivs { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/8.", "1/4",
                                             "1/2T", "1/4.", "1/2", "1/2.", "1 bar", "2 bars", "4 bars", "8 bars" };
inline constexpr double lfoBeatsPerCycle[16] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0,
                                                 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0, 8.0, 16.0, 32.0 };
inline constexpr int numLFOs = 8;

// ---------------------------------------------------------------- parametri float (modulabili dagli LFO)
struct FloatDef { const char* id; const char* name; float lo, hi, def; const char* unit; float skew; };

enum FloatIdx { kResynth, kMix, kOutGain, kMeldX, kMeldY, kEmphAmt, kEmphFocus, kSplit, kShiftSt, kShiftHz,
                kComp, kFBoost, kRoot, kColor, kGlide, kNumFloat };

inline constexpr FloatDef floatDefs[kNumFloat] = {
    { "resynth",     "Resynth",   0.f,    100.f,  0.f,   "%",   1.f },
    { "mix",         "Mix",       0.f,    100.f,  100.f, "%",   1.f },
    { "outGain",     "Output",   -24.f,   12.f,   0.f,   "dB",  1.f },
    { "meldX",       "X Timbre",  0.f,    100.f,  0.f,   "%",   1.f },
    { "meldY",       "Y Pitch",   0.f,    100.f,  0.f,   "%",   1.f },
    { "emphAmount",  "Emphasis", -100.f,  100.f,  0.f,   "%",   1.f },
    { "emphFocus",   "Focus",     0.f,    100.f,  50.f,  "%",   1.f },
    { "split",       "Split",    -100.f,  100.f,  0.f,   "%",   1.f },
    { "shiftSt",     "Shift",    -24.f,   24.f,   0.f,   "st",  1.f },
    { "shiftHz",     "Shift Hz", -1000.f, 1000.f, 0.f,   "Hz",  1.f },
    { "comp",        "Comp",      0.f,    100.f,  0.f,   "%",   1.f },
    { "fBoost",      "F-Boost",   0.f,    12.f,   0.f,   "dB",  1.f },
    { "root",        "Root",      0.f,    100.f,  0.f,   "%",   1.f },
    { "colorAmount", "Color",     0.f,    100.f,  0.f,   "%",   1.f },
    { "glide",       "Glide",     1.f,    1000.f, 80.f,  "ms",  0.4f },
};

inline juce::String lfoParam (int lfo, const char* suffix) { return "lfo" + juce::String (lfo + 1) + "_" + suffix; }
inline juce::ParameterID pid (const juce::String& s) { return juce::ParameterID { s, 1 }; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto choice = [&] (const String& id, const String& name, const StringArray& c, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (pid (id), name, c, def)); };

    choice ("fftSize", "FFT Size", fftChoices, 1);
    choice ("engine", "Engine", engineChoices, 0);
    p.push_back (std::make_unique<AudioParameterBool> (pid ("limiter"), "Limiter", true));
    choice ("meldMode", "MELD Mode", meldModes, 0);
    p.push_back (std::make_unique<AudioParameterBool> (pid ("meldFold"), "MELD Octave Fold", true));
    choice ("emphCurve", "Emphasis Curve", curveChoices, 0);
    choice ("scale", "Color Scale", scaleChoices, 1);
    choice ("key", "Color Key", keyChoices, 0);
    choice ("preserveLow", "Preserve Low End", lowChoices, 0);

    for (const auto& d : floatDefs)
    {
        NormalisableRange<float> r (d.lo, d.hi);
        if (d.skew != 1.f) r.setSkewForCentre (d.lo + (d.hi - d.lo) * 0.08f);
        p.push_back (std::make_unique<AudioParameterFloat> (pid (d.id), d.name, r, d.def,
                                                           AudioParameterFloatAttributes().withLabel (d.unit)));
    }

    for (int i = 0; i < numLFOs; ++i)
    {
        choice (lfoParam (i, "mode"), "LFO " + String (i + 1) + " Rate Mode", lfoRateModes, 0);
        choice (lfoParam (i, "div"), "LFO " + String (i + 1) + " Sync Rate", lfoSyncDivs, 7);
        NormalisableRange<float> hz (0.01f, 20.f);
        hz.setSkewForCentre (1.f);
        p.push_back (std::make_unique<AudioParameterFloat> (pid (lfoParam (i, "hz")), "LFO " + String (i + 1) + " Rate", hz, 1.f,
                                                           AudioParameterFloatAttributes().withLabel ("Hz")));
        choice (lfoParam (i, "trig"), "LFO " + String (i + 1) + " Trigger", lfoTrigModes, 0);
        p.push_back (std::make_unique<AudioParameterBool> (pid (lfoParam (i, "bi")), "LFO " + String (i + 1) + " Bipolar", true));
    }
    return { p.begin(), p.end() };
}
} // namespace sf::params
