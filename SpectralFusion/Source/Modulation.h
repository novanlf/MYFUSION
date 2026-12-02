#pragma once
#include "Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace sf
{
//==============================================================================
// Forma d'onda dell'LFO: punti (x,y) con curvatura per segmento.
struct LFOShape
{
    static constexpr int maxPts = 32;
    int n = 2;
    float x[maxPts] {}, y[maxPts] {}, c[maxPts] {};

    float eval (float p) const
    {
        if (n < 2) return 0.5f;
        p = juce::jlimit (0.f, 0.99999f, p);
        int i = 0;
        while (i < n - 2 && p >= x[i + 1]) ++i;
        const float span = x[i + 1] - x[i];
        float t = span > 1e-6f ? (p - x[i]) / span : 0.f;
        const float cc = c[i];
        t = cc >= 0.f ? std::pow (t, 1.f + 3.f * cc) : 1.f - std::pow (1.f - t, 1.f - 3.f * cc);
        return y[i] + (y[i + 1] - y[i]) * t;
    }

    static const juce::StringArray& presetNames()
    {
        static const juce::StringArray n { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random Steps", "Decay", "Attack" };
        return n;
    }

    static LFOShape preset (int idx, juce::Random* rnd = nullptr)
    {
        LFOShape s;
        auto pt = [&s] (float px, float py, float pc = 0.f) { s.x[s.n] = px; s.y[s.n] = py; s.c[s.n] = pc; ++s.n; };
        s.n = 0;
        switch (idx)
        {
            case 0: for (int i = 0; i <= 16; ++i) pt ((float) i / 16.f, 0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * (float) i / 16.f)); break;
            case 1: pt (0, 0); pt (0.5f, 1); pt (1, 0); break;
            case 2: pt (0, 0); pt (1, 1); break;
            case 3: pt (0, 1); pt (1, 0); break;
            case 4: pt (0, 1); pt (0.4999f, 1); pt (0.5001f, 0); pt (1, 0); break;
            case 5:
            {
                juce::Random local (7);
                auto& r = rnd ? *rnd : local;
                for (int i = 0; i < 8; ++i)
                {
                    const float v = r.nextFloat();
                    pt ((float) i / 8.f, v);
                    pt (i == 7 ? 1.f : (float) (i + 1) / 8.f - 0.001f, v);
                }
                break;
            }
            case 6: pt (0, 1, -0.8f); pt (1, 0); break;
            default: pt (0, 0, 0.8f); pt (1, 1); break;
        }
        return s;
    }

    juce::String toString() const
    {
        juce::String s;
        for (int i = 0; i < n; ++i) s << juce::String (x[i], 4) << "," << juce::String (y[i], 4) << "," << juce::String (c[i], 3) << ";";
        return s;
    }

    static LFOShape fromString (const juce::String& str)
    {
        LFOShape s;
        s.n = 0;
        for (auto& tok : juce::StringArray::fromTokens (str, ";", ""))
        {
            auto v = juce::StringArray::fromTokens (tok, ",", "");
            if (v.size() < 3 || s.n >= maxPts) continue;
            s.x[s.n] = juce::jlimit (0.f, 1.f, v[0].getFloatValue());
            s.y[s.n] = juce::jlimit (0.f, 1.f, v[1].getFloatValue());
            s.c[s.n] = juce::jlimit (-1.f, 1.f, v[2].getFloatValue());
            ++s.n;
        }
        if (s.n < 2) return preset (0);
        s.x[0] = 0.f;
        s.x[s.n - 1] = 1.f;
        for (int i = 1; i < s.n; ++i) s.x[i] = juce::jmax (s.x[i], s.x[i - 1] + 0.0005f);
        s.x[s.n - 1] = 1.f;
        return s;
    }
};

//==============================================================================
class LFOUnit
{
public:
    LFOUnit() { audioShape = uiShape; }

    void setShape (const LFOShape& s)
    {
        { juce::SpinLock::ScopedLockType l (lock); uiShape = s; }
        dirty = true;
    }
    LFOShape getShape() const { juce::SpinLock::ScopedLockType l (lock); return uiShape; }
    void trigger() { trigFlag = true; }

    // Thread audio. trigMode: 0 Free, 1 Retrigger, 2 One-Shot
    float process (int numSamples, double sr, double bpm, bool playing, double ppq, bool havePpq,
                   bool sync, int div, float hz, int trigMode, bool bipolar)
    {
        if (dirty.exchange (false))
        {
            juce::SpinLock::ScopedTryLockType l (lock);
            if (l.isLocked()) audioShape = uiShape; else dirty = true;
        }
        const bool startEdge = playing && ! wasPlaying;
        wasPlaying = playing;
        const bool trig = trigFlag.exchange (false) || (trigMode != 0 && startEdge);
        const double bpc = params::lfoBeatsPerCycle[juce::jlimit (0, 15, div)];
        const double cps = (sync ? bpm / 60.0 / bpc : (double) hz) / sr;

        if (trigMode == 0)
        {
            if (sync && playing && havePpq) phase = ppq / bpc - std::floor (ppq / bpc);
            else { phase += cps * numSamples; phase -= std::floor (phase); }
        }
        else if (trigMode == 1)
        {
            if (trig) phase = 0.0;
            else { phase += cps * numSamples; phase -= std::floor (phase); }
        }
        else
        {
            if (trig) { phase = 0.0; running = true; }
            else if (running)
            {
                phase += cps * numSamples;
                if (phase >= 1.0) { phase = 1.0; running = false; }
            }
        }
        const float y = audioShape.eval ((float) juce::jmin (phase, 0.99999));
        phaseOut = (float) phase;
        return bipolar ? y * 2.f - 1.f : y;
    }

    std::atomic<float> phaseOut { 0.f };

private:
    mutable juce::SpinLock lock;
    LFOShape uiShape = LFOShape::preset (0), audioShape;
    std::atomic<bool> dirty { false }, trigFlag { false };
    double phase = 0.0;
    bool running = false, wasPlaying = false;
};

//==============================================================================
// Matrice di modulazione: LFO -> parametro float. Letta lock-free dal thread audio.
class ModEngine
{
public:
    static constexpr int maxSlots = 64;
    struct Slot { std::atomic<int> lfo { -1 }, param { -1 }; std::atomic<float> depth { 0.f }; };

    Slot slots[maxSlots];
    std::atomic<float> offset[params::kNumFloat];      // offset normalizzato corrente (per la UI)
    std::atomic<float> lfoValue[params::numLFOs];
    LFOUnit lfos[params::numLFOs];

    ModEngine()
    {
        for (auto& o : offset) o = 0.f;
        for (auto& v : lfoValue) v = 0.f;
        resetShapes();
    }

    void resetShapes()
    {
        static const int defaults[8] = { 0, 1, 2, 4, 0, 1, 2, 4 };
        for (int i = 0; i < params::numLFOs; ++i) lfos[i].setShape (LFOShape::preset (defaults[i]));
    }

    void assign (int lfo, int param, float depth)
    {
        for (auto& s : slots)
            if (s.lfo.load() == lfo && s.param.load() == param) { s.depth.store (depth); return; }
        for (auto& s : slots)
            if (s.lfo.load() < 0)
            {
                s.depth.store (depth); s.param.store (param); s.lfo.store (lfo);
                return;
            }
    }
    void removeSlot (int i) { slots[i].lfo.store (-1); slots[i].param.store (-1); }
    void removeParam (int param) { for (int i = 0; i < maxSlots; ++i) if (slots[i].param.load() == param) removeSlot (i); }
    void clear() { for (int i = 0; i < maxSlots; ++i) removeSlot (i); }

    std::vector<int> slotsFor (int param) const
    {
        std::vector<int> r;
        for (int i = 0; i < maxSlots; ++i)
            if (slots[i].lfo.load() >= 0 && slots[i].param.load() == param) r.push_back (i);
        return r;
    }

    juce::ValueTree toTree() const
    {
        juce::ValueTree t ("MOD");
        for (auto& s : slots)
        {
            const int l = s.lfo.load(), p = s.param.load();
            if (l < 0 || p < 0 || p >= params::kNumFloat) continue;
            juce::ValueTree v ("SLOT");
            v.setProperty ("lfo", l, nullptr);
            v.setProperty ("param", params::floatDefs[p].id, nullptr);
            v.setProperty ("depth", s.depth.load(), nullptr);
            t.appendChild (v, nullptr);
        }
        for (int i = 0; i < params::numLFOs; ++i)
        {
            juce::ValueTree v ("LFO");
            v.setProperty ("idx", i, nullptr);
            v.setProperty ("shape", lfos[i].getShape().toString(), nullptr);
            t.appendChild (v, nullptr);
        }
        return t;
    }

    void fromTree (const juce::ValueTree& t)
    {
        clear();
        resetShapes();
        if (! t.isValid()) return;
        for (auto v : t)
        {
            if (v.hasType ("SLOT"))
            {
                const auto id = v["param"].toString();
                for (int p = 0; p < params::kNumFloat; ++p)
                    if (id == params::floatDefs[p].id)
                        assign (juce::jlimit (0, params::numLFOs - 1, (int) v["lfo"]), p, (float) v["depth"]);
            }
            else if (v.hasType ("LFO"))
            {
                const int i = (int) v["idx"];
                if (i >= 0 && i < params::numLFOs) lfos[i].setShape (LFOShape::fromString (v["shape"].toString()));
            }
        }
    }
};
} // namespace sf
