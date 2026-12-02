#include "PluginEditor.h"

using namespace sf::params;
using namespace sf::ui;

namespace
{
// dispone i componenti in una riga di celle uguali
void placeRow (juce::Rectangle<int> area, std::initializer_list<juce::Component*> comps, int inset = 2)
{
    if (comps.size() == 0) return;
    const int w = area.getWidth() / (int) comps.size();
    for (auto* c : comps)
        c->setBounds (area.removeFromLeft (w).reduced (inset, 0));
}
} // namespace

//==============================================================================
SpectralFusionAudioProcessorEditor::SpectralFusionAudioProcessorEditor (SpectralFusionAudioProcessor& p)
    : AudioProcessorEditor (p), proc (p), spectrum (p), pad (p), lfoEditor (p)
{
    setLookAndFeel (&laf);
    setResizable (true, true);
    setResizeLimits (900, 620, 2400, 1500);

    for (auto* b : { &presetBtn, &prevBtn, &nextBtn, &saveBtn, &delBtn, &initBtn }) addAndMakeVisible (*b);
    presetBtn.onClick = [this] { showPresetMenu(); };
    prevBtn.onClick = [this] { proc.presets.prev(); };
    nextBtn.onClick = [this] { proc.presets.next(); };
    saveBtn.onClick = [this] { showSaveDialog(); };
    delBtn.onClick = [this] { showDeleteDialog(); };
    initBtn.onClick = [this] { proc.presets.init(); };
    proc.presets.onChange = [this]
    {
        presetBtn.setButtonText (proc.presets.currentLabel());
        delBtn.setEnabled (proc.presets.currentIsUser());
    };
    proc.presets.onChange();

    addCombo (fftBox, fftChoices, "fftSize");
    addCombo (engineBox, engineChoices, "engine");
    addToggle (limiterBtn, "limiter");
    addCombo (meldModeBox, meldModes, "meldMode");
    addToggle (foldBtn, "meldFold");
    addCombo (curveBox, curveChoices, "emphCurve");
    addCombo (scaleBox, scaleChoices, "scale");
    addCombo (keyBox, keyChoices, "key");
    addCombo (lowBox, lowChoices, "preserveLow");
    for (int i = 0; i < kNumFloat; ++i) addKnob (i);
    addAndMakeVisible (spectrum);
    addAndMakeVisible (pad);

    // ---- LFO
    addAndMakeVisible (lfoEditor);
    addAndMakeVisible (dragHandle);
    addAndMakeVisible (shapeBox);
    addAndMakeVisible (trigBtn);
    shapeBox.addItem ("Load shape...", 1);
    for (int i = 0; i < sf::LFOShape::presetNames().size(); ++i) shapeBox.addItem (sf::LFOShape::presetNames()[i], 2 + i);
    shapeBox.setSelectedId (1, juce::dontSendNotification);
    shapeBox.onChange = [this]
    {
        if (shapeBox.getSelectedId() >= 2) lfoEditor.applyPreset (shapeBox.getSelectedId() - 2);
        shapeBox.setSelectedId (1, juce::dontSendNotification);
    };
    trigBtn.onClick = [this] { proc.mod.lfos[(size_t) selLfo].trigger(); };

    for (int i = 0; i < numLFOs; ++i)
    {
        auto& t = lfoTabs[(size_t) i];
        t.setButtonText ("LFO " + juce::String (i + 1));
        t.setClickingTogglesState (true);
        t.setRadioGroupId (101);
        t.onClick = [this, i] { selectLfo (i); };
        addAndMakeVisible (t);

        auto& c = lfoCtl[(size_t) i];
        c.mode.addItemList (lfoRateModes, 1);
        c.div.addItemList (lfoSyncDivs, 1);
        c.trig.addItemList (lfoTrigModes, 1);
        c.aMode = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, lfoParam (i, "mode"), c.mode);
        c.aDiv = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, lfoParam (i, "div"), c.div);
        c.aTrig = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, lfoParam (i, "trig"), c.trig);
        c.aBi = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, lfoParam (i, "bi"), c.bi);
        c.hz = std::make_unique<SFKnob> (proc, proc.apvts.getParameter (lfoParam (i, "hz")), -1, "Rate");
        c.mode.onChange = [this] { selectLfo (selLfo); };
        for (juce::Component* comp : std::initializer_list<juce::Component*> { &c.mode, &c.div, &c.trig, &c.bi, c.hz.get() })
            addAndMakeVisible (comp);
    }
    lfoTabs[0].setToggleState (true, juce::dontSendNotification);
    selectLfo (0);

    proc.modelChanged.addChangeListener (this);
    setSize (1180, 780);
}

SpectralFusionAudioProcessorEditor::~SpectralFusionAudioProcessorEditor()
{
    proc.modelChanged.removeChangeListener (this);
    proc.presets.onChange = nullptr;
    setLookAndFeel (nullptr);
}

void SpectralFusionAudioProcessorEditor::addCombo (juce::ComboBox& cb, const juce::StringArray& items, const juce::String& id)
{
    cb.addItemList (items, 1);
    addAndMakeVisible (cb);
    comboAtts.push_back (std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, cb));
}

void SpectralFusionAudioProcessorEditor::addToggle (juce::ToggleButton& b, const juce::String& id)
{
    addAndMakeVisible (b);
    btnAtts.push_back (std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, b));
}

void SpectralFusionAudioProcessorEditor::addKnob (int i)
{
    knobs[(size_t) i] = std::make_unique<SFKnob> (proc, proc.apvts.getParameter (floatDefs[i].id), i, floatDefs[i].name);
    addAndMakeVisible (*knobs[(size_t) i]);
}

void SpectralFusionAudioProcessorEditor::selectLfo (int i)
{
    selLfo = i;
    lfoTabs[(size_t) i].setToggleState (true, juce::dontSendNotification);
    lfoEditor.setLfo (i);
    dragHandle.setLfo (i);
    for (int k = 0; k < numLFOs; ++k)
    {
        auto& c = lfoCtl[(size_t) k];
        const bool vis = k == i, sync = c.mode.getSelectedItemIndex() == 0;
        c.mode.setVisible (vis);
        c.div.setVisible (vis && sync);
        c.hz->setVisible (vis && ! sync);
        c.trig.setVisible (vis);
        c.bi.setVisible (vis);
    }
}

void SpectralFusionAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    lfoEditor.refresh();
    proc.presets.onChange();
    selectLfo (selLfo);
    repaint();
}

//==============================================================================
void SpectralFusionAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu root;
    const auto& list = proc.presets.list();
    for (const auto& cat : categories)
    {
        juce::PopupMenu sub;
        bool any = false;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].category == cat)
            {
                sub.addItem ((int) i + 1, list[i].name + (list[i].factory ? "" : "   (user)"), true, (int) i == proc.presets.getCurrent());
                any = true;
            }
        if (any) root.addSubMenu (cat, sub);
    }
    root.addSeparator();
    root.addItem (100000, "Rescan user presets");
    juce::Component::SafePointer<SpectralFusionAudioProcessorEditor> safe (this);
    root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r >= 100000) safe->proc.presets.rescan();
        else safe->proc.presets.load (r - 1);
    });
}

void SpectralFusionAudioProcessorEditor::showSaveDialog()
{
    auto* aw = new juce::AlertWindow ("Save preset", "Nome e categoria del preset utente", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", proc.presets.currentIsUser() ? proc.presets.list()[(size_t) proc.presets.getCurrent()].name : juce::String(), "Nome:");
    aw->addComboBox ("cat", categories, "Categoria:");
    aw->getComboBoxComponent ("cat")->setSelectedItemIndex (categories.indexOf ("User"));
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<SpectralFusionAudioProcessorEditor> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        const int ci = juce::jmax (0, aw->getComboBoxComponent ("cat")->getSelectedItemIndex());
        safe->proc.presets.saveUser (aw->getTextEditorContents ("name"), categories[ci]);
    }), true);
}

void SpectralFusionAudioProcessorEditor::showDeleteDialog()
{
    if (! proc.presets.currentIsUser()) return;
    auto* aw = new juce::AlertWindow ("Delete preset", "Eliminare definitivamente \"" + proc.presets.list()[(size_t) proc.presets.getCurrent()].name + "\"?",
                                      juce::MessageBoxIconType::WarningIcon);
    aw->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<SpectralFusionAudioProcessorEditor> safe (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int r)
    {
        if (r == 1 && safe != nullptr) safe->proc.presets.deleteCurrent();
    }), true);
}

//==============================================================================
void SpectralFusionAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace col;
    g.setGradientFill (juce::ColourGradient (bg.brighter (0.05f), 0.f, 0.f, bg, 0.f, (float) getHeight(), false));
    g.fillAll();
    g.setColour (accent);
    g.setFont (juce::Font (juce::FontOptions (24.f).withStyle ("Bold")));
    g.drawText ("SpectralFusion", titleArea.removeFromTop (28), juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (10.f);
    g.drawText ("spectral resynthesis  -  personal build", titleArea, juce::Justification::centredLeft);
    for (auto& [title, rect] : panels)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (rect.toFloat(), 8.f);
        g.setColour (line);
        g.drawRoundedRectangle (rect.toFloat().reduced (0.5f), 8.f, 1.f);
        g.setColour (dim);
        g.setFont (10.5f);
        g.drawText (title, rect.getX() + 10, rect.getY() + 4, rect.getWidth() - 20, 14, juce::Justification::left);
    }
}

void SpectralFusionAudioProcessorEditor::resized()
{
    panels.clear();
    auto r = getLocalBounds().reduced (10);
    auto header = r.removeFromTop (38);
    titleArea = header.removeFromLeft (230);
    auto bar = header.withSizeKeepingCentre (juce::jmin (header.getWidth(), 660), 30);
    prevBtn.setBounds (bar.removeFromLeft (30)); bar.removeFromLeft (4);
    initBtn.setBounds (bar.removeFromRight (56)); bar.removeFromRight (4);
    delBtn.setBounds (bar.removeFromRight (64)); bar.removeFromRight (4);
    saveBtn.setBounds (bar.removeFromRight (60)); bar.removeFromRight (4);
    nextBtn.setBounds (bar.removeFromRight (30)); bar.removeFromRight (4);
    presetBtn.setBounds (bar);
    r.removeFromTop (8);

    auto lfoArea = r.removeFromBottom (juce::jlimit (200, 380, (int) ((float) r.getHeight() * 0.36f)));
    r.removeFromBottom (8);
    auto row1 = r.removeFromTop ((int) ((float) r.getHeight() * 0.54f));
    r.removeFromTop (8);
    auto row2 = r;
    const int gap = 8;

    // ---- riga 1: Resynth/Master | analizzatore | MELD
    auto left = row1.removeFromLeft ((int) ((float) row1.getWidth() * 0.23f));
    row1.removeFromLeft (gap);
    auto right = row1.removeFromRight ((int) ((float) row1.getWidth() * 0.36f));
    row1.removeFromRight (gap);
    spectrum.setBounds (row1);
    panels.push_back ({ "RESYNTH / MASTER", left });
    panels.push_back ({ "MELD  -  SIDECHAIN MORPH", right });

    auto L = left.reduced (8);
    L.removeFromTop (16);
    placeRow (L.removeFromBottom (28), { &engineBox, &fftBox, &limiterBtn }, 3);
    L.removeFromBottom (4);
    placeRow (L, { knobs[kResynth].get(), knobs[kMix].get(), knobs[kOutGain].get() });

    auto R = right.reduced (8);
    R.removeFromTop (16);
    auto top = R.removeFromTop (28);
    foldBtn.setBounds (top.removeFromRight (112));
    meldModeBox.setBounds (top.reduced (0, 0));
    R.removeFromTop (6);
    pad.setBounds (R.removeFromLeft (juce::jmin (R.getHeight(), (int) ((float) R.getWidth() * 0.62f))));
    R.removeFromLeft (6);
    knobs[kMeldX]->setBounds (R.removeFromTop (R.getHeight() / 2));
    knobs[kMeldY]->setBounds (R);

    // ---- riga 2: Harmonic Sculpting | Low-End
    auto sculpt = row2.removeFromLeft ((int) ((float) row2.getWidth() * 0.58f));
    row2.removeFromLeft (gap);
    panels.push_back ({ "HARMONIC SCULPTING", sculpt });
    panels.push_back ({ "LOW-END  &  FUNDAMENTAL", row2 });
    auto S = sculpt.reduced (8);
    S.removeFromTop (16);
    curveBox.setBounds (S.removeFromBottom (28).removeFromLeft (170));
    S.removeFromBottom (4);
    placeRow (S, { knobs[kEmphAmt].get(), knobs[kEmphFocus].get(), knobs[kSplit].get(), knobs[kShiftSt].get(), knobs[kShiftHz].get(), knobs[kComp].get() });

    auto Lo = row2.reduced (8);
    Lo.removeFromTop (16);
    placeRow (Lo.removeFromBottom (28), { &scaleBox, &keyBox, &lowBox }, 3);
    Lo.removeFromBottom (4);
    placeRow (Lo, { knobs[kFBoost].get(), knobs[kRoot].get(), knobs[kColor].get(), knobs[kGlide].get() });

    // ---- LFO
    panels.push_back ({ "MODULATION  -  8 LFO  (trascina il blocco viola su una manopola; click destro sulla manopola per profondita'/rimozione; Alt+click = rimuovi)", lfoArea });
    auto M = lfoArea.reduced (8);
    M.removeFromTop (16);
    auto strip = M.removeFromTop (28);
    dragHandle.setBounds (strip.removeFromRight (juce::jmin (300, strip.getWidth() / 3)));
    strip.removeFromRight (6);
    const int tw = strip.getWidth() / numLFOs;
    for (int i = 0; i < numLFOs; ++i) lfoTabs[(size_t) i].setBounds (strip.removeFromLeft (tw).reduced (2, 0));
    M.removeFromTop (6);
    auto ctl = M.removeFromRight ((int) ((float) M.getWidth() * 0.34f));
    M.removeFromRight (8);
    lfoEditor.setBounds (M);

    auto colA = ctl.removeFromLeft ((int) ((float) ctl.getWidth() * 0.42f)).reduced (3, 0);
    auto colB = ctl.removeFromLeft ((int) ((float) ctl.getWidth() * 0.62f)).reduced (3, 0);
    auto colC = ctl.reduced (3, 0);
    shapeBox.setBounds (colA.removeFromTop (26)); colA.removeFromTop (6);
    const auto modeRect = colA.removeFromTop (26); colA.removeFromTop (6);
    const auto divRect = colA.removeFromTop (26);
    const auto trigRect = colB.removeFromTop (26); colB.removeFromTop (6);
    const auto biRect = colB.removeFromTop (26); colB.removeFromTop (6);
    trigBtn.setBounds (colB.removeFromTop (26));
    for (auto& c : lfoCtl)
    {
        c.mode.setBounds (modeRect);
        c.div.setBounds (divRect);
        c.trig.setBounds (trigRect);
        c.bi.setBounds (biRect);
        c.hz->setBounds (colC.withTrimmedTop (0));
    }
}
