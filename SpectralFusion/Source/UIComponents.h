#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace sf::ui
{
namespace col
{
inline const juce::Colour bg { 0xff0d0f13 }, panel { 0xff161a21 }, panel2 { 0xff1f242e }, line { 0xff2c3340 },
    text { 0xffe8eaf0 }, dim { 0xff8b93a5 }, accent { 0xffff8a3d }, cyan { 0xff3dd6ff }, mod { 0xffb66dff }, pink { 0xffff5fa2 };
}

//==============================================================================
class SFLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SFLookAndFeel()
    {
        using namespace col;
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::ComboBox::backgroundColourId, panel2);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.darker (0.3f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TextButton::buttonColourId, panel2);
        setColour (juce::TextButton::buttonOnColourId, accent.darker (0.25f));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accent);
        setColour (juce::ToggleButton::tickDisabledColourId, dim);
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, panel2);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line);
        setColour (juce::Slider::thumbColourId, accent);
        setColour (juce::Slider::trackColourId, accent.darker (0.2f));
        setColour (juce::Slider::backgroundColourId, panel2);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, line);
    }
};

//==============================================================================
// Pannello per regolare la profondita' (bipolare) di una singola assegnazione LFO -> parametro.
class ModDepthPanel : public juce::Component
{
public:
    ModDepthPanel (SpectralFusionAudioProcessor& p, int slot, std::function<void()> changed)
        : proc (p), slotIdx (slot), onChanged (std::move (changed))
    {
        title.setText ("LFO " + juce::String (proc.mod.slots[slot].lfo.load() + 1) + " depth  (negativo = inverte)", juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (12.f)));
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setRange (-100.0, 100.0, 1.0);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 20);
        slider.setTextValueSuffix (" %");
        slider.setDoubleClickReturnValue (true, 50.0);
        slider.setValue (proc.mod.slots[slot].depth.load() * 100.0, juce::dontSendNotification);
        slider.onValueChange = [this]
        {
            proc.mod.slots[(size_t) slotIdx].depth.store ((float) slider.getValue() * 0.01f);
            if (onChanged) onChanged();
        };
        remove.setButtonText ("Rimuovi modulazione");
        remove.onClick = [this]
        {
            proc.mod.removeSlot (slotIdx);
            proc.modelChanged.sendChangeMessage();
            if (onChanged) onChanged();
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>()) cb->dismiss();
        };
        addAndMakeVisible (title);
        addAndMakeVisible (slider);
        addAndMakeVisible (remove);
        setSize (280, 100);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        title.setBounds (r.removeFromTop (20));
        slider.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        remove.setBounds (r.removeFromTop (24));
    }

private:
    SpectralFusionAudioProcessor& proc;
    int slotIdx;
    std::function<void()> onChanged;
    juce::Label title;
    juce::Slider slider;
    juce::TextButton remove;
};

//==============================================================================
// Manopola custom: drag verticale, Shift = fine, rotellina, doppio click = reset, Ctrl/Cmd + doppio click = inserimento valore,
// click destro = menu, Alt + click = rimuove le modulazioni. Bersaglio del drag-and-drop degli LFO.
class SFKnob : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
{
public:
    SFKnob (SpectralFusionAudioProcessor& p, juce::RangedAudioParameter* par, int modIdx, const juce::String& label)
        : proc (p), param (par), modIndex (modIdx), name (label),
          att (*par, [this] (float v) { curReal = v; repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
        startTimerHz (30);
        setTooltip();
    }

    void setTooltip() {}

    void paint (juce::Graphics& g) override
    {
        using namespace col;
        auto b = getLocalBounds().toFloat();
        auto nameA = b.removeFromTop (14.f);
        auto valA = b.removeFromBottom (14.f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        auto k = b.withSizeKeepingCentre (d, d).reduced (4.f);
        const float cx = k.getCentreX(), cy = k.getCentreY(), rad = k.getWidth() * 0.5f;
        const float a0 = juce::degreesToRadians (-135.f), a1 = juce::degreesToRadians (135.f);
        const float norm = param->convertTo0to1 (curReal);
        auto ang = [&] (float n) { return a0 + juce::jlimit (0.f, 1.f, n) * (a1 - a0); };

        g.setColour (dragOver ? mod : dim);
        g.setFont (11.f);
        g.drawText (name, nameA.toNearestInt(), juce::Justification::centred);

        juce::Path track;
        track.addCentredArc (cx, cy, rad, rad, 0.f, a0, a1, true);
        g.setColour (line);
        g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const bool bipolar = param->getNormalisableRange().start < 0.f && param->getNormalisableRange().end > 0.f;
        const float from = bipolar ? param->convertTo0to1 (0.f) : 0.f;
        juce::Path val;
        val.addCentredArc (cx, cy, rad, rad, 0.f, ang (from), ang (norm), true);
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        float modNow = 0.f;
        if (modIndex >= 0)
        {
            auto slots = proc.mod.slotsFor (modIndex);
            if (! slots.empty())
            {
                float lo = 0.f, hi = 0.f;
                for (int s : slots)
                {
                    const float dep = proc.mod.slots[(size_t) s].depth.load();
                    const bool bi = proc.apvts.getRawParameterValue (params::lfoParam (proc.mod.slots[(size_t) s].lfo.load(), "bi"))->load() > 0.5f;
                    if (bi) { lo -= std::fabs (dep); hi += std::fabs (dep); }
                    else { lo += juce::jmin (0.f, dep); hi += juce::jmax (0.f, dep); }
                }
                juce::Path mr;
                mr.addCentredArc (cx, cy, rad + 4.f, rad + 4.f, 0.f, ang (norm + lo), ang (norm + hi), true);
                g.setColour (mod.withAlpha (0.9f));
                g.strokePath (mr, juce::PathStrokeType (2.f));
                modNow = proc.mod.offset[modIndex].load();
                const float da = ang (norm + modNow);
                g.setColour (mod.brighter (0.4f));
                g.fillEllipse (cx + (rad + 4.f) * std::sin (da) - 3.f, cy - (rad + 4.f) * std::cos (da) - 3.f, 6.f, 6.f);
            }
        }

        const float body = rad * 0.72f;
        g.setColour (panel2);
        g.fillEllipse (cx - body, cy - body, body * 2.f, body * 2.f);
        const float pa = ang (norm + modNow);
        g.setColour (text);
        g.drawLine (cx + body * 0.25f * std::sin (pa), cy - body * 0.25f * std::cos (pa),
                    cx + body * 0.95f * std::sin (pa), cy - body * 0.95f * std::cos (pa), 2.2f);

        g.setColour (text);
        g.setFont (11.f);
        g.drawText (param->getText (param->convertTo0to1 (curReal), 12) + " " + param->getLabel(), valA.toNearestInt(), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { showMenu(); return; }
        if (e.mods.isAltDown() && modIndex >= 0)
        {
            proc.mod.removeParam (modIndex);
            proc.modelChanged.sendChangeMessage();
            repaint();
            return;
        }
        dragging = true;
        dragStartNorm = param->convertTo0to1 (curReal);
        att.beginGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float dy = (float) -e.getDistanceFromDragStartY();
        const float n = juce::jlimit (0.f, 1.f, dragStartNorm + dy / (e.mods.isShiftDown() ? 1500.f : 180.f));
        att.setValueAsPartOfGesture (param->convertFrom0to1 (n));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) { att.endGesture(); dragging = false; }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown()) enterValue();
        else att.setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float step = w.deltaY * (e.mods.isShiftDown() ? 0.03f : 0.3f);
        const float n = juce::jlimit (0.f, 1.f, param->convertTo0to1 (curReal) + step);
        att.setValueAsCompleteGesture (param->convertFrom0to1 (n));
    }

    // drag-and-drop dagli LFO
    bool isInterestedInDragSource (const SourceDetails& d) override { return modIndex >= 0 && d.description.toString().startsWith ("lfo:"); }
    void itemDragEnter (const SourceDetails&) override { dragOver = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dragOver = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dragOver = false;
        const int lfo = juce::jlimit (0, params::numLFOs - 1, d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue());
        proc.mod.assign (lfo, modIndex, 0.5f);
        proc.modelChanged.sendChangeMessage();
        repaint();
    }

private:
    void timerCallback() override
    {
        if (modIndex < 0) return;
        const float o = proc.mod.offset[modIndex].load();
        if (o != lastOffset) { lastOffset = o; repaint(); }
    }

    void enterValue()
    {
        auto* aw = new juce::AlertWindow (name, "Inserisci un valore (" + param->getLabel() + ")", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("v", param->getText (param->convertTo0to1 (curReal), 16));
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<SFKnob> safe (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int r)
        {
            if (r == 1 && safe != nullptr)
            {
                const float n = juce::jlimit (0.f, 1.f, safe->param->getValueForText (aw->getTextEditorContents ("v")));
                safe->att.setValueAsCompleteGesture (safe->param->convertFrom0to1 (n));
            }
        }), true);
    }

    void showMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Inserisci valore...");
        m.addItem (2, "Reset al default");
        std::vector<int> slots;
        if (modIndex >= 0) slots = proc.mod.slotsFor (modIndex);
        if (! slots.empty())
        {
            m.addSeparator();
            for (size_t i = 0; i < slots.size(); ++i)
                m.addItem (10 + (int) i, "Modulazione LFO " + juce::String (proc.mod.slots[(size_t) slots[i]].lfo.load() + 1)
                                             + "  (" + juce::String (juce::roundToInt (proc.mod.slots[(size_t) slots[i]].depth.load() * 100.f)) + "%)...");
            m.addItem (100, "Rimuovi tutte le modulazioni");
        }
        juce::Component::SafePointer<SFKnob> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, slots] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1) safe->enterValue();
            else if (r == 2) safe->att.setValueAsCompleteGesture (safe->param->convertFrom0to1 (safe->param->getDefaultValue()));
            else if (r == 100) { safe->proc.mod.removeParam (safe->modIndex); safe->proc.modelChanged.sendChangeMessage(); safe->repaint(); }
            else if (r >= 10 && (size_t) (r - 10) < slots.size())
                juce::CallOutBox::launchAsynchronously (std::make_unique<ModDepthPanel> (safe->proc, slots[(size_t) (r - 10)], [safe] { if (safe != nullptr) safe->repaint(); }),
                                                        safe->getScreenBounds(), nullptr);
        });
    }

    SpectralFusionAudioProcessor& proc;
    juce::RangedAudioParameter* param;
    int modIndex;
    juce::String name;
    float curReal = 0.f, dragStartNorm = 0.f, lastOffset = 0.f;
    bool dragging = false, dragOver = false;
    juce::ParameterAttachment att;
};

//==============================================================================
// Pad X/Y del MELD: X = trasferimento timbro/formanti/inviluppo, Y = trasferimento pitch/armonia.
class XYPad : public juce::Component, private juce::Timer
{
public:
    explicit XYPad (SpectralFusionAudioProcessor& p)
        : proc (p), px (p.apvts.getParameter ("meldX")), py (p.apvts.getParameter ("meldY")),
          attX (*px, [this] (float) { repaint(); }, nullptr), attY (*py, [this] (float) { repaint(); }, nullptr)
    {
        attX.sendInitialUpdate();
        attY.sendInitialUpdate();
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace col;
        auto b = getLocalBounds().toFloat().reduced (1.f);
        g.setColour (panel2);
        g.fillRoundedRectangle (b, 6.f);
        g.setColour (line);
        for (int i = 1; i < 4; ++i)
        {
            g.drawVerticalLine ((int) (b.getX() + b.getWidth() * (float) i / 4.f), b.getY(), b.getBottom());
            g.drawHorizontalLine ((int) (b.getY() + b.getHeight() * (float) i / 4.f), b.getX(), b.getRight());
        }
        g.drawRoundedRectangle (b, 6.f, 1.f);
        const float nx = px->getValue(), ny = py->getValue();
        const float mx = juce::jlimit (0.f, 1.f, nx + proc.mod.offset[params::kMeldX].load());
        const float my = juce::jlimit (0.f, 1.f, ny + proc.mod.offset[params::kMeldY].load());
        auto pos = [&] (float x, float y) { return juce::Point<float> (b.getX() + x * b.getWidth(), b.getBottom() - y * b.getHeight()); };
        auto p = pos (nx, ny), pm = pos (mx, my);
        g.setColour (accent.withAlpha (0.25f));
        g.drawLine (b.getX(), p.y, b.getRight(), p.y);
        g.drawLine (p.x, b.getY(), p.x, b.getBottom());
        if (pm != p)
        {
            g.setColour (mod);
            g.drawEllipse (pm.x - 8.f, pm.y - 8.f, 16.f, 16.f, 2.f);
        }
        g.setColour (accent);
        g.fillEllipse (p.x - 7.f, p.y - 7.f, 14.f, 14.f);
        g.setColour (dim);
        g.setFont (10.f);
        g.drawText ("X  TIMBRE / FORMANTI >", getLocalBounds().removeFromBottom (14).reduced (6, 0), juce::Justification::centredRight);
        g.drawText ("Y  PITCH / ARMONIA >", getLocalBounds().removeFromTop (14).reduced (6, 0), juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override { attX.beginGesture(); attY.beginGesture(); set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
    void mouseUp (const juce::MouseEvent&) override { attX.endGesture(); attY.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        attX.setValueAsCompleteGesture (px->convertFrom0to1 (0.f));
        attY.setValueAsCompleteGesture (py->convertFrom0to1 (0.f));
    }

private:
    void set (const juce::MouseEvent& e)
    {
        const float nx = juce::jlimit (0.f, 1.f, (float) e.x / (float) getWidth());
        const float ny = juce::jlimit (0.f, 1.f, 1.f - (float) e.y / (float) getHeight());
        attX.setValueAsPartOfGesture (px->convertFrom0to1 (nx));
        attY.setValueAsPartOfGesture (py->convertFrom0to1 (ny));
    }
    void timerCallback() override { repaint(); }

    SpectralFusionAudioProcessor& proc;
    juce::RangedAudioParameter *px, *py;
    juce::ParameterAttachment attX, attY;
};

//==============================================================================
// Analizzatore centrale: spettro in ingresso, spettro risintetizzato, inviluppo (formanti), F0.
class SpectrumView : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumView (SpectralFusionAudioProcessor& p) : proc (p)
    {
        for (int i = 0; i < kN; ++i) sIn[i] = sOut[i] = sEnv[i] = -120.f;
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace col;
        auto b = getLocalBounds().toFloat();
        g.setColour (panel2);
        g.fillRoundedRectangle (b, 6.f);
        auto r = b.reduced (8.f, 6.f);
        r.removeFromBottom (12.f);
        g.setFont (9.f);
        for (int db = -90; db <= 0; db += 30)
        {
            const float y = r.getBottom() - (float) (db + 100) / 100.f * r.getHeight();
            g.setColour (line);
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (dim);
            g.drawText (juce::String (db), (int) r.getX() + 2, (int) y - 11, 30, 10, juce::Justification::left);
        }
        for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
        {
            const float x = r.getX() + std::log (f / 20.f) / std::log (1000.f) * r.getWidth();
            g.setColour (line);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (dim);
            g.drawText (f >= 1000.f ? juce::String ((int) (f / 1000.f)) + "k" : juce::String ((int) f), (int) x - 15, (int) r.getBottom() + 1, 30, 11, juce::Justification::centred);
        }
        auto build = [&] (const float* a, bool close)
        {
            juce::Path p;
            for (int i = 0; i < kN; ++i)
            {
                const float x = r.getX() + (float) i / (float) (kN - 1) * r.getWidth();
                const float y = r.getBottom() - (juce::jlimit (-100.f, 0.f, a[i]) + 100.f) / 100.f * r.getHeight();
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            if (close) { p.lineTo (r.getRight(), r.getBottom()); p.lineTo (r.getX(), r.getBottom()); p.closeSubPath(); }
            return p;
        };
        g.setColour (cyan.withAlpha (0.14f));
        g.fillPath (build (sIn, true));
        g.setColour (cyan.withAlpha (0.8f));
        g.strokePath (build (sIn, false), juce::PathStrokeType (1.f));
        g.setColour (accent.withAlpha (0.28f));
        g.fillPath (build (sOut, true));
        g.setColour (accent);
        g.strokePath (build (sOut, false), juce::PathStrokeType (1.6f));
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.strokePath (build (sEnv, false), juce::PathStrokeType (1.f));

        auto marker = [&] (float f, juce::Colour c, const juce::String& label, int row)
        {
            if (f < 20.f) return;
            const float x = r.getX() + std::log (f / 20.f) / std::log (1000.f) * r.getWidth();
            g.setColour (c.withAlpha (0.7f));
            for (float y = r.getY(); y < r.getBottom(); y += 6.f) g.drawVerticalLine ((int) x, y, y + 3.f);
            g.setColour (c);
            g.setFont (11.f);
            g.drawText (label, (int) x + 4, (int) r.getY() + 2 + row * 13, 110, 12, juce::Justification::left);
        };
        if (f0 > 0.f && voiced > 0.3f) marker (f0, accent, "F0 " + juce::String (f0, 1) + " Hz  " + noteName (f0), 0);
        if (f0s > 0.f) marker (f0s, pink, "SC " + juce::String (f0s, 1) + " Hz", 1);

        g.setFont (10.f);
        g.setColour (cyan);
        g.drawText ("INPUT", getLocalBounds().removeFromTop (16).removeFromRight (150).removeFromLeft (50), juce::Justification::centred);
        g.setColour (accent);
        g.drawText ("RESYNTH", getLocalBounds().removeFromTop (16).removeFromRight (100), juce::Justification::centred);
        g.setColour (dim);
        g.drawText ("ENV", getLocalBounds().removeFromTop (16).removeFromRight (190).removeFromLeft (40), juce::Justification::centred);
    }

private:
    static constexpr int kN = sf::kDisplayPoints;

    static juce::String noteName (float f)
    {
        static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int m = (int) std::lround (69.0 + 12.0 * std::log2 (f / 440.0));
        return juce::String (n[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1);
    }

    void timerCallback() override
    {
        auto& d = proc.engine.display;
        for (int i = 0; i < kN; ++i)
        {
            auto upd = [] (float& s, float v) { s = v > s ? v : s + (v - s) * 0.3f; };
            upd (sIn[i], d.in[i].load (std::memory_order_relaxed));
            upd (sOut[i], d.out[i].load (std::memory_order_relaxed));
            upd (sEnv[i], d.env[i].load (std::memory_order_relaxed));
        }
        f0 = d.f0.load();
        f0s = d.f0Sc.load();
        voiced = d.voiced.load();
        repaint();
    }

    SpectralFusionAudioProcessor& proc;
    float sIn[kN], sOut[kN], sEnv[kN], f0 = 0.f, f0s = 0.f, voiced = 0.f;
};

//==============================================================================
// Editor grafico dell'LFO a punti/curve.
class LFOEditor : public juce::Component, private juce::Timer
{
public:
    explicit LFOEditor (SpectralFusionAudioProcessor& p) : proc (p)
    {
        shape = proc.mod.lfos[0].getShape();
        startTimerHz (30);
    }

    void setLfo (int i) { idx = i; refresh(); }
    void refresh() { shape = proc.mod.lfos[(size_t) idx].getShape(); repaint(); }
    void applyPreset (int presetIdx)
    {
        shape = sf::LFOShape::preset (presetIdx, &rnd);
        commit();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace col;
        g.setColour (panel2);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.f);
        auto r = area();
        g.setColour (line);
        for (int i = 0; i <= 4; ++i)
        {
            g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.f), r.getX(), r.getRight());
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.f), r.getY(), r.getBottom());
        }
        juce::Path p;
        for (int i = 0; i <= 240; ++i)
        {
            const float ph = (float) i / 240.f;
            const auto pt = juce::Point<float> (r.getX() + ph * r.getWidth(), r.getBottom() - shape.eval (ph) * r.getHeight());
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        juce::Path fill (p);
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();
        g.setColour (mod.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (mod);
        g.strokePath (p, juce::PathStrokeType (2.f));

        const float ph = proc.mod.lfos[(size_t) idx].phaseOut.load();
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawVerticalLine ((int) (r.getX() + ph * r.getWidth()), r.getY(), r.getBottom());

        for (int i = 0; i < shape.n - 1; ++i)
        {
            const auto h = handlePos (i);
            g.setColour (panel);
            g.fillEllipse (h.x - 4.f, h.y - 4.f, 8.f, 8.f);
            g.setColour (dim);
            g.drawEllipse (h.x - 4.f, h.y - 4.f, 8.f, 8.f, 1.f);
        }
        for (int i = 0; i < shape.n; ++i)
        {
            const auto q = pointPos (i);
            g.setColour (accent);
            g.fillEllipse (q.x - 5.f, q.y - 5.f, 10.f, 10.f);
        }
        g.setColour (dim);
        g.setFont (10.f);
        g.drawText ("doppio click: aggiungi/rimuovi punto  |  trascina il cerchietto di un segmento: curva", getLocalBounds().removeFromBottom (14).reduced (6, 0), juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = 0;
        const auto pt = e.position;
        if (e.mods.isPopupMenu())
        {
            const int h = hitPoint (pt);
            if (h > 0 && h < shape.n - 1) removePoint (h);
            return;
        }
        if (int h = hitPoint (pt); h >= 0) { mode = 1; dragIdx = h; return; }
        if (int s = hitHandle (pt); s >= 0) { mode = 2; dragIdx = s; startC = shape.c[s]; }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto r = area();
        if (mode == 1)
        {
            const float y = juce::jlimit (0.f, 1.f, (r.getBottom() - e.position.y) / r.getHeight());
            shape.y[dragIdx] = y;
            if (dragIdx > 0 && dragIdx < shape.n - 1)
            {
                const float x = (e.position.x - r.getX()) / r.getWidth();
                shape.x[dragIdx] = juce::jlimit (shape.x[dragIdx - 1] + 0.001f, shape.x[dragIdx + 1] - 0.001f, x);
            }
            commit();
        }
        else if (mode == 2)
        {
            const bool up = shape.y[dragIdx + 1] >= shape.y[dragIdx];
            const float dy = (float) -e.getDistanceFromDragStartY() / 70.f;
            shape.c[dragIdx] = juce::jlimit (-1.f, 1.f, startC + (up ? dy : -dy));
            commit();
        }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int h = hitPoint (e.position);
        if (h > 0 && h < shape.n - 1) { removePoint (h); return; }
        if (h >= 0 || shape.n >= sf::LFOShape::maxPts) return;
        auto r = area();
        const float x = juce::jlimit (0.002f, 0.998f, (e.position.x - r.getX()) / r.getWidth());
        const float y = juce::jlimit (0.f, 1.f, (r.getBottom() - e.position.y) / r.getHeight());
        int at = 1;
        while (at < shape.n && shape.x[at] < x) ++at;
        for (int i = shape.n; i > at; --i) { shape.x[i] = shape.x[i - 1]; shape.y[i] = shape.y[i - 1]; shape.c[i] = shape.c[i - 1]; }
        shape.x[at] = x; shape.y[at] = y; shape.c[at] = 0.f;
        ++shape.n;
        commit();
    }

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10.f, 10.f).withTrimmedBottom (10.f); }
    juce::Point<float> pointPos (int i) const { auto r = area(); return { r.getX() + shape.x[i] * r.getWidth(), r.getBottom() - shape.y[i] * r.getHeight() }; }
    juce::Point<float> handlePos (int i) const
    {
        auto r = area();
        const float c = shape.c[i];
        float t = 0.5f;
        t = c >= 0.f ? std::pow (t, 1.f + 3.f * c) : 1.f - std::pow (1.f - t, 1.f - 3.f * c);
        const float x = 0.5f * (shape.x[i] + shape.x[i + 1]), y = shape.y[i] + (shape.y[i + 1] - shape.y[i]) * t;
        return { r.getX() + x * r.getWidth(), r.getBottom() - y * r.getHeight() };
    }
    int hitPoint (juce::Point<float> p) const
    {
        for (int i = 0; i < shape.n; ++i) if (pointPos (i).getDistanceFrom (p) < 9.f) return i;
        return -1;
    }
    int hitHandle (juce::Point<float> p) const
    {
        for (int i = 0; i < shape.n - 1; ++i) if (handlePos (i).getDistanceFrom (p) < 8.f) return i;
        return -1;
    }
    void removePoint (int h)
    {
        for (int i = h; i < shape.n - 1; ++i) { shape.x[i] = shape.x[i + 1]; shape.y[i] = shape.y[i + 1]; shape.c[i] = shape.c[i + 1]; }
        --shape.n;
        commit();
    }
    void commit()
    {
        proc.mod.lfos[(size_t) idx].setShape (shape);
        repaint();
    }
    void timerCallback() override { repaint(); }

    SpectralFusionAudioProcessor& proc;
    sf::LFOShape shape;
    juce::Random rnd;
    int idx = 0, mode = 0, dragIdx = 0;
    float startC = 0.f;
};

//==============================================================================
// Maniglia da trascinare su una manopola per assegnare l'LFO selezionato.
class LFODragHandle : public juce::Component
{
public:
    void setLfo (int i) { idx = i; repaint(); }
    void paint (juce::Graphics& g) override
    {
        using namespace col;
        g.setColour (mod.withAlpha (0.25f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.f);
        g.setColour (mod);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.f, 1.2f);
        g.setColour (text);
        g.setFont (12.f);
        g.drawText ("LFO " + juce::String (idx + 1) + "  :::  trascina su una manopola", getLocalBounds(), juce::Justification::centred);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 5) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! c->isDragAndDropActive()) c->startDragging ("lfo:" + juce::String (idx), this);
    }

private:
    int idx = 0;
};
} // namespace sf::ui
