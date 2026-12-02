// Test standalone del motore DSP (nessuna dipendenza da JUCE).
// Compila: g++ -std=c++20 -O2 -I../Source engine_test.cpp ../Source/SpectralEngine.cpp -o engine_test
#include "SpectralEngine.h"
#include <chrono>
#include <cstdio>
#include <random>

using namespace sf;
static const double SR = 48000.0;

static std::vector<float> harmonicTone (double f, int n, int nHarm = 8, double phase0 = 0.0)
{
    std::vector<float> x ((size_t) n, 0.f);
    for (int i = 0; i < n; ++i)
    {
        double s = 0;
        for (int h = 1; h <= nHarm; ++h) s += std::sin (2 * M_PI * f * h * i / SR + phase0 * h) / h;
        x[(size_t) i] = (float) (0.35 * s);
    }
    return x;
}

static std::vector<float> run (SpectralEngine& e, const std::vector<float>& in, const std::vector<float>& sc)
{
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        float a[2] = { in[i], in[i] }, b[2] = { sc[i], sc[i] }, o[2];
        e.processSample (a, b, o);
        out[i] = o[0];
    }
    return out;
}

static double peakFreq (const std::vector<float>& x, size_t start, double lo, double hi)
{
    const int M = 32768;
    FFT f; f.init (M);
    std::vector<Cpx> b ((size_t) M);
    for (int i = 0; i < M; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * M_PI * i / M);
        b[(size_t) i] = { (float) (w * x[start + (size_t) i]), 0.f };
    }
    f.transform (b.data(), false);
    int kb = 0; double mb = 0;
    for (int k = (int) (lo * M / SR); k < (int) (hi * M / SR); ++k)
        if (magOf (b[(size_t) k]) > mb) { mb = magOf (b[(size_t) k]); kb = k; }
    const double a = std::log (magOf (b[(size_t) kb - 1])), c = std::log (magOf (b[(size_t) kb])), d = std::log (magOf (b[(size_t) kb + 1]));
    const double delta = 0.5 * (a - d) / (a - 2 * c + d);
    return (kb + delta) * SR / M;
}

int main()
{
    int fails = 0;
    const int len = (int) (3 * SR);
    std::vector<float> zeros ((size_t) len, 0.f);

    // 1) Identita' + latenza: out(t) == in(t - N)
    for (int si = 0; si < 3; ++si)
    {
        SpectralEngine e; e.prepare (SR, 2, si);
        auto in = harmonicTone (110.0, len);
        auto out = run (e, in, zeros);
        double maxErr = 0;
        for (int i = len / 2; i < len; ++i) maxErr = std::max (maxErr, (double) std::fabs (out[(size_t) i] - in[(size_t) (i - e.latency())]));
        std::printf ("[identity N=%d] latency=%d maxErr=%.2e %s\n", SpectralEngine::kSizes[si], e.latency(), maxErr, maxErr < 2e-3 ? "OK" : "FAIL");
        fails += maxErr >= 2e-3;
    }

    // 2) Color: A#2 (116.54 Hz) in Do maggiore -> deve andare a 110 o 123.47 Hz
    {
        SpectralEngine e; e.prepare (SR, 2, 2);
        EngineParams p; p.color = 1.f; p.scale = 1; p.key = 0; p.glideMs = 1.f; e.setParams (p);
        auto in = harmonicTone (116.54, len);
        auto out = run (e, in, zeros);
        const double f = peakFreq (out, (size_t) (len - 32768 - 100), 90, 150);
        const bool ok = std::fabs (f - 110.0) < 1.5 || std::fabs (f - 123.47) < 1.5;
        std::printf ("[color] 116.54 Hz -> %.2f Hz %s\n", f, ok ? "OK" : "FAIL");
        fails += ! ok;
    }

    // 3) Resynth: toni armonici + rumore -> il rumore inter-armonico deve calare
    {
        std::mt19937 rng (1); std::normal_distribution<float> nd (0.f, 0.05f);
        auto in = harmonicTone (150.0, len, 6);
        for (auto& s : in) s += nd (rng);
        auto measure = [&] (float resynth)
        {
            SpectralEngine e; e.prepare (SR, 2, 2);
            EngineParams p; p.resynth = resynth; e.setParams (p);
            auto out = run (e, in, zeros);
            double en = 0; int c = 0;
            const int M = 16384; FFT f; f.init (M);
            std::vector<Cpx> b ((size_t) M);
            for (int i = 0; i < M; ++i) b[(size_t) i] = { (float) ((0.5 - 0.5 * std::cos (2 * M_PI * i / M)) * out[(size_t) (len - M + i)]), 0.f };
            f.transform (b.data(), false);
            for (int k = (int) (1000.0 * M / SR); k < (int) (5000.0 * M / SR); ++k)
            {
                const double fr = k * SR / M, ph = std::fmod (fr / 150.0, 1.0);
                if (ph > 0.4 && ph < 0.6) { en += magOf (b[(size_t) k]) * magOf (b[(size_t) k]); ++c; }
            }
            return 10 * std::log10 (en / c + 1e-20);
        };
        const double a = measure (0.f), b = measure (1.f);
        std::printf ("[resynth] inter-harmonic floor: %.1f dB -> %.1f dB %s\n", a, b, b < a - 12 ? "OK" : "FAIL");
        fails += ! (b < a - 12);
    }

    // 4) MELD: tutte le modalita' con sidechain rumoroso, controlla finitezza e livello
    {
        std::mt19937 rng (2); std::normal_distribution<float> nd (0.f, 0.2f);
        std::vector<float> sc ((size_t) len);
        for (auto& s : sc) s = nd (rng);
        auto in = harmonicTone (110.0, len);
        for (int m = 0; m < 10; ++m)
        {
            SpectralEngine e; e.prepare (SR, 2, 1);
            EngineParams p; p.meldMode = m; p.meldX = 0.8f; p.meldY = 0.5f; e.setParams (p);
            auto out = run (e, in, sc);
            double mx = 0; bool fin = true;
            for (float s : out) { mx = std::max (mx, (double) std::fabs (s)); fin = fin && std::isfinite (s); }
            const bool ok = fin && mx < 20.0;
            std::printf ("[meld mode %d] peak=%.2f %s\n", m, mx, ok ? "OK" : "FAIL");
            fails += ! ok;
        }
    }

    // 5) MELD Y: pitch trasferito dal sidechain (220 Hz) sul main (110 Hz), x=0
    {
        SpectralEngine e; e.prepare (SR, 2, 2);
        EngineParams p; p.meldY = 1.f; p.meldMode = 1; p.meldX = 0.f; p.glideMs = 1.f; p.meldFold = false; e.setParams (p);
        auto in = harmonicTone (110.0, len);
        auto sc = harmonicTone (220.0, len);
        auto out = run (e, in, sc);
        const double f = peakFreq (out, (size_t) (len - 32768 - 100), 150, 300);
        std::printf ("[meld Y] 110 Hz main + 220 Hz sidechain -> %.2f Hz %s\n", f, std::fabs (f - 220.0) < 2.5 ? "OK" : "FAIL");
        fails += std::fabs (f - 220.0) >= 2.5;
    }

    // 6) Tutti i parametri estremi + cambio dimensione FFT: nessun NaN
    {
        SpectralEngine e; e.prepare (SR, 2, 0);
        std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1.f, 1.f);
        auto in = harmonicTone (80.0, len, 12);
        auto sc = harmonicTone (330.0, len, 5);
        EngineParams p;
        bool fin = true; double mx = 0;
        for (int blk = 0; blk < 60; ++blk)
        {
            p.classic = blk & 1; p.resynth = std::fabs (u (rng)); p.meldMode = blk % 10; p.meldX = std::fabs (u (rng)); p.meldY = std::fabs (u (rng));
            p.emphCurve = blk % 5; p.emphAmt = u (rng); p.emphFocus = std::fabs (u (rng)); p.split = u (rng);
            p.shiftSt = 24 * u (rng); p.shiftHz = 1000 * u (rng); p.comp = std::fabs (u (rng)); p.fBoostDb = 12 * std::fabs (u (rng));
            p.root = std::fabs (u (rng)); p.color = std::fabs (u (rng)); p.scale = blk % 5; p.key = blk % 12; p.glideMs = 50; p.lowCutHz = (blk % 4) * 50.f;
            e.setParams (p);
            if (blk % 15 == 14) e.setSizeIndex ((blk / 15) % 3);
            for (int i = 0; i < 2400; ++i)
            {
                const size_t t = (size_t) (blk * 2400 + i);
                float a[2] = { in[t], in[t] }, b[2] = { sc[t], sc[t] }, o[2];
                e.processSample (a, b, o);
                fin = fin && std::isfinite (o[0]); mx = std::max (mx, (double) std::fabs (o[0]));
            }
        }
        std::printf ("[stress] finite=%d peak=%.2f %s\n", (int) fin, mx, fin && mx < 50 ? "OK" : "FAIL");
        fails += ! (fin && mx < 50);
    }

    // 7) CPU
    {
        SpectralEngine e; e.prepare (SR, 2, 1);
        EngineParams p; p.resynth = 1.f; p.color = 1.f; p.meldX = 0.5f; p.meldY = 0.5f; p.comp = 0.5f; e.setParams (p);
        auto in = harmonicTone (110.0, len); auto sc = harmonicTone (220.0, len);
        const auto t0 = std::chrono::steady_clock::now();
        run (e, in, sc);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("[cpu] 3 s di audio stereo (N=2048, tutte le feature) in %.3f s -> %.1f%% di un core\n", sec, 100.0 * sec / 3.0);
    }

    std::printf (fails ? "\n%d TEST FALLITI\n" : "\nTUTTI I TEST OK\n", fails);
    return fails != 0;
}
