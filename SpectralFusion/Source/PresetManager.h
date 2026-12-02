#pragma once
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>

class SpectralFusionAudioProcessor;

// Preset di fabbrica (nel codice) + preset utente (.sfpreset, XML) in Documents/SpectralFusion/Presets/<Categoria>/
class PresetManager
{
public:
    struct Preset
    {
        juce::String name, category;
        bool factory = true;
        int factoryIdx = -1;
        juce::File file;
    };

    explicit PresetManager (SpectralFusionAudioProcessor& p);

    void rescan();
    const std::vector<Preset>& list() const { return presets; }
    int getCurrent() const { return current; }
    bool currentIsUser() const { return current >= 0 && current < (int) presets.size() && ! presets[(size_t) current].factory; }
    juce::String currentLabel() const;
    juce::File getUserFolder() const;

    void load (int index);
    void next();
    void prev();
    void init();
    bool saveUser (const juce::String& name, const juce::String& category);
    bool deleteCurrent();

    std::function<void()> onChange;

private:
    void applyFactory (int idx);
    SpectralFusionAudioProcessor& proc;
    std::vector<Preset> presets;
    int current = -1;
};
