#include "PresetManager.h"
#include "PluginProcessor.h"
#include <tuple>

using namespace sf::params;

namespace
{
using V = std::vector<std::pair<const char*, float>>;
struct ModSpec { int lfo; const char* param; float depth; };

struct FactoryDef
{
    const char* name;
    const char* category;
    V values;                                  // valori reali (indici per i parametri a scelta)
    std::vector<ModSpec> mods;                 // assegnazioni LFO -> parametro
    std::vector<std::pair<int, int>> shapes;   // (lfo, forma preset)
};

// meldMode: 0 Envelope 1 CrossSynth 2 Gate 3 Max 4 Min 5 Ducking 6 PhaseSwap 7 Add 8 BandVocoder 9 HarmonicMask
// fftSize: 0=1024 1=2048 2=4096 | emphCurve: 0 Lin 1 Exp 2 Log 3 Bell 4 HiShelf | scale: 0 Chrom 1 Maj 2 nMin 3 hMin 4 Dor
// preserveLow: 0 Off 1 60Hz 2 100Hz 3 150Hz | engine: 0 Modern 1 Classic
const std::vector<FactoryDef>& factoryDefs()
{
    static const std::vector<FactoryDef> defs = {
        { "Clean Sub Root", "Bass", { { "resynth", 100 }, { "fBoost", 6 }, { "root", 55 }, { "comp", 20 }, { "fftSize", 2 } }, {}, {} },
        { "Even Warmth", "Bass", { { "engine", 1 }, { "resynth", 70 }, { "split", 60 }, { "emphAmount", -20 }, { "emphCurve", 1 }, { "fBoost", 3 } }, {}, {} },
        { "Bass Autotune Minor", "Bass", { { "colorAmount", 100 }, { "scale", 2 }, { "key", 0 }, { "glide", 60 }, { "resynth", 80 }, { "fftSize", 2 } }, {}, {} },
        { "Odd Growl", "Bass", { { "split", -80 }, { "emphAmount", 50 }, { "emphCurve", 3 }, { "emphFocus", 40 }, { "comp", 40 }, { "resynth", 60 },
                                 { "preserveLow", 2 }, { "lfo1_mode", 0 }, { "lfo1_div", 7 } },
          { { 0, "emphFocus", 0.4f } }, { { 0, 1 } } },
        { "Vocal Clean", "Vocals", { { "resynth", 85 }, { "comp", 30 }, { "emphCurve", 4 }, { "emphAmount", 25 }, { "emphFocus", 55 } }, {}, {} },
        { "Formant Up", "Vocals", { { "shiftSt", 5 }, { "resynth", 60 }, { "comp", 20 } }, {}, {} },
        { "Harmonizer (Sidechain)", "Vocals", { { "meldMode", 0 }, { "meldY", 100 }, { "meldX", 40 }, { "meldFold", 1 }, { "glide", 120 }, { "resynth", 40 } }, {}, {} },
        { "Hollow Square", "Synths", { { "engine", 1 }, { "split", -100 }, { "resynth", 100 } }, {}, {} },
        { "Sweep Combs", "Synths", { { "resynth", 100 }, { "emphCurve", 3 }, { "emphAmount", 70 }, { "emphFocus", 50 }, { "lfo1_mode", 0 }, { "lfo1_div", 12 } },
          { { 0, "emphFocus", 0.8f } }, { { 0, 1 } } },
        { "Octave Shimmer", "Synths", { { "shiftSt", 12 }, { "emphCurve", 1 }, { "emphAmount", 40 }, { "resynth", 60 } }, {}, {} },
        { "Kick Tonal Sculpt", "Drums", { { "fftSize", 0 }, { "resynth", 40 }, { "fBoost", 8 }, { "comp", 30 }, { "preserveLow", 1 } }, {}, {} },
        { "Snare Ducker (Sidechain)", "Drums", { { "fftSize", 0 }, { "meldMode", 5 }, { "meldX", 70 } }, {}, {} },
        { "Drum Gate Vocoder (Sidechain)", "Drums", { { "fftSize", 0 }, { "meldMode", 2 }, { "meldX", 100 } }, {}, {} },
        { "Spectral Vocoder (Sidechain)", "FX", { { "meldMode", 8 }, { "meldX", 100 } }, {}, {} },
        { "Cross Synth (Sidechain)", "FX", { { "meldMode", 1 }, { "meldX", 70 } }, {}, {} },
        { "Metallic Shift", "FX", { { "engine", 1 }, { "shiftHz", 300 }, { "shiftSt", 7 }, { "emphCurve", 2 }, { "emphAmount", 50 }, { "resynth", 70 } }, {}, {} },
        { "Phase Morph (Sidechain)", "FX", { { "meldMode", 6 }, { "meldX", 80 } }, {}, {} },
        { "Random Harmonics", "FX", { { "resynth", 100 }, { "lfo1_mode", 0 }, { "lfo1_div", 4 } }, { { 0, "split", 0.8f } }, { { 0, 5 } } },
    };
    return defs;
}

int categoryRank (const juce::String& c)
{
    const int i = categories.indexOf (c);
    return i < 0 ? 99 : i;
}
} // namespace

//==============================================================================
PresetManager::PresetManager (SpectralFusionAudioProcessor& p) : proc (p) {}

juce::File PresetManager::getUserFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("SpectralFusion").getChildFile ("Presets");
}

void PresetManager::rescan()
{
    juce::String keepName;
    if (current >= 0 && current < (int) presets.size()) keepName = presets[(size_t) current].name;
    presets.clear();
    int i = 0;
    for (const auto& d : factoryDefs())
    {
        Preset p;
        p.name = d.name; p.category = d.category; p.factory = true; p.factoryIdx = i++;
        presets.push_back (p);
    }
    auto folder = getUserFolder();
    if (folder.isDirectory())
        for (auto& f : folder.findChildFiles (juce::File::findFiles, true, "*.sfpreset"))
        {
            Preset p;
            p.name = f.getFileNameWithoutExtension(); p.factory = false; p.file = f; p.category = "User";
            if (auto xml = juce::parseXML (f))
                if (xml->hasAttribute ("category")) p.category = xml->getStringAttribute ("category");
            presets.push_back (p);
        }
    std::stable_sort (presets.begin(), presets.end(), [] (const Preset& a, const Preset& b)
    {
        if (categoryRank (a.category) != categoryRank (b.category)) return categoryRank (a.category) < categoryRank (b.category);
        if (a.factory != b.factory) return a.factory;
        return a.name.compareIgnoreCase (b.name) < 0;
    });
    current = -1;
    for (int k = 0; k < (int) presets.size(); ++k)
        if (keepName.isNotEmpty() && presets[(size_t) k].name == keepName) current = k;
}

juce::String PresetManager::currentLabel() const
{
    if (current < 0 || current >= (int) presets.size()) return "Init";
    return presets[(size_t) current].category + "  /  " + presets[(size_t) current].name;
}

void PresetManager::applyFactory (int idx)
{
    const auto& d = factoryDefs()[(size_t) idx];
    proc.resetToDefaults();
    for (auto& v : d.values) proc.setParamReal (v.first, v.second);
    for (auto& s : d.shapes) proc.mod.lfos[s.first].setShape (sf::LFOShape::preset (s.second));
    for (auto& m : d.mods)
        for (int p = 0; p < kNumFloat; ++p)
            if (juce::String (floatDefs[p].id) == m.param) proc.mod.assign (m.lfo, p, m.depth);
    proc.modelChanged.sendChangeMessage();
}

void PresetManager::load (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& p = presets[(size_t) index];
    if (p.factory) applyFactory (p.factoryIdx);
    else if (auto xml = juce::parseXML (p.file)) proc.restoreState (juce::ValueTree::fromXml (*xml));
    current = index;
    if (onChange) onChange();
}

void PresetManager::next() { if (! presets.empty()) load (current < 0 ? 0 : (current + 1) % (int) presets.size()); }
void PresetManager::prev() { if (! presets.empty()) load (current < 0 ? (int) presets.size() - 1 : (current + (int) presets.size() - 1) % (int) presets.size()); }

void PresetManager::init()
{
    proc.resetToDefaults();
    current = -1;
    if (onChange) onChange();
}

bool PresetManager::saveUser (const juce::String& name, const juce::String& category)
{
    const auto clean = name.trim();
    if (clean.isEmpty()) return false;
    const auto cat = categories.contains (category) ? category : juce::String ("User");
    auto dir = getUserFolder().getChildFile (cat);
    if (! dir.createDirectory().wasOk()) return false;
    auto file = dir.getChildFile (juce::File::createLegalFileName (clean) + ".sfpreset");
    auto tree = proc.captureState();
    tree.setProperty ("category", cat, nullptr);
    tree.setProperty ("presetName", clean, nullptr);
    auto xml = tree.createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return false;
    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (! presets[(size_t) i].factory && presets[(size_t) i].file == file) current = i;
    if (onChange) onChange();
    return true;
}

bool PresetManager::deleteCurrent()
{
    if (! currentIsUser()) return false;
    const bool ok = presets[(size_t) current].file.deleteFile();
    current = -1;
    rescan();
    if (onChange) onChange();
    return ok;
}
