#pragma once
#include "PluginProcessor.h"
#include "UIComponents.h"

class SpectralFusionAudioProcessorEditor : public juce::AudioProcessorEditor,
                                           public juce::DragAndDropContainer,
                                           private juce::ChangeListener
{
public:
    explicit SpectralFusionAudioProcessorEditor (SpectralFusionAudioProcessor&);
    ~SpectralFusionAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void selectLfo (int i);
    void showPresetMenu();
    void showSaveDialog();
    void showDeleteDialog();
    void addCombo (juce::ComboBox& cb, const juce::StringArray& items, const juce::String& id);
    void addToggle (juce::ToggleButton& b, const juce::String& id);
    void addKnob (int floatIdx);

    SpectralFusionAudioProcessor& proc;
    sf::ui::SFLookAndFeel laf;

    // header / preset manager
    juce::TextButton presetBtn, prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Save" }, delBtn { "Delete" }, initBtn { "Init" };

    // combo / toggle globali
    juce::ComboBox fftBox, engineBox, curveBox, scaleBox, keyBox, lowBox, meldModeBox;
    juce::ToggleButton limiterBtn { "Limiter" }, foldBtn { "Octave fold" };
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtts;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> btnAtts;

    std::array<std::unique_ptr<sf::ui::SFKnob>, sf::params::kNumFloat> knobs;
    sf::ui::SpectrumView spectrum;
    sf::ui::XYPad pad;

    // LFO
    struct LfoCtl
    {
        juce::ComboBox mode, div, trig;
        juce::ToggleButton bi { "Bipolar" };
        std::unique_ptr<sf::ui::SFKnob> hz;
        std::unique_ptr<APVTS::ComboBoxAttachment> aMode, aDiv, aTrig;
        std::unique_ptr<APVTS::ButtonAttachment> aBi;
    };
    sf::ui::LFOEditor lfoEditor;
    sf::ui::LFODragHandle dragHandle;
    std::array<juce::TextButton, sf::params::numLFOs> lfoTabs;
    std::array<LfoCtl, sf::params::numLFOs> lfoCtl;
    juce::ComboBox shapeBox;
    juce::TextButton trigBtn { "Trigger" };
    int selLfo = 0;

    std::vector<std::pair<juce::String, juce::Rectangle<int>>> panels;
    juce::Rectangle<int> titleArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectralFusionAudioProcessorEditor)
};
