// SpectralFusion - motore DSP spettrale (C++20 puro, nessuna dipendenza da JUCE).
// STFT 75% overlap, pitch tracking YIN, risintesi armonica, MELD sidechain.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sf
{
constexpr int kMaxFFT = 4096;
constexpr int kMaxBins = kMaxFFT / 2 + 1;
constexpr int kMaxPartials = 1024;
constexpr int kDisplayPoints = 320;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

struct Cpx
{
    float re = 0.f, im = 0.f;
};
inline Cpx operator+ (Cpx a, Cpx b) { return { a.re + b.re, a.im + b.im }; }
inline Cpx operator- (Cpx a, Cpx b) { return { a.re - b.re, a.im - b.im }; }
inline Cpx operator* (Cpx a, Cpx b) { return { a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; }
inline Cpx operator* (Cpx a, float s) { return { a.re * s, a.im * s }; }
inline float magOf (Cpx a) { return std::sqrt (a.re * a.re + a.im * a.im); }

//==============================================================================
class FFT
{
public:
    void init (int n);
    void transform (Cpx* x, bool inverse) const; // inversa NON normalizzata
    int size() const { return N; }

private:
    int N = 0;
    std::vector<Cpx> tw;
    std::vector<int> rev;
};

//==============================================================================
// YIN su segnale decimato (~12 kHz), range 35 Hz - 1200 Hz.
class PitchTracker
{
public:
    void prepare (double sampleRate);
    void reset();
    void push (float x)
    {
        acc += x;
        if (++cnt == D) { ring[(size_t) wr] = acc / (float) D; wr = (wr + 1) % S; cnt = 0; acc = 0.f; }
    }
    void estimate (float& f0, float& conf, float& rms);

private:
    int D = 4, tauMin = 2, tauMax = 300, W = 300, S = 600, wr = 0, cnt = 0;
    double srD = 11025.0;
    float acc = 0.f;
    std::vector<float> ring, lin;
    std::vector<double> diff, cm;
};

//==============================================================================
struct EngineParams
{
    bool classic = false;
    float resynth = 0.f;                 // 0..1
    int meldMode = 0;
    float meldX = 0.f, meldY = 0.f;      // 0..1
    bool meldFold = true;
    int emphCurve = 0;
    float emphAmt = 0.f;                 // -1..1
    float emphFocus = 0.5f;              // 0..1
    float split = 0.f;                   // -1 (dispari) .. +1 (pari)
    float shiftSt = 0.f, shiftHz = 0.f;
    float comp = 0.f;                    // 0..1
    float fBoostDb = 0.f;                // 0..12
    float root = 0.f;                    // 0..1
    float color = 0.f;                   // 0..1
    int scale = 0, key = 0;
    float glideMs = 80.f;
    float lowCutHz = 0.f;                // 0 = off
};

struct DisplayData
{
    std::atomic<float> in[kDisplayPoints], out[kDisplayPoints], env[kDisplayPoints];
    std::atomic<float> f0 { 0.f }, f0Sc { 0.f }, voiced { 0.f };
};

//==============================================================================
class SpectralEngine
{
public:
    static constexpr int kSizes[3] = { 1024, 2048, 4096 };

    void prepare (double sampleRate, int numChannels, int sizeIndex);
    void setSizeIndex (int idx);                 // thread audio, nessuna allocazione
    int sizeIndex() const { return sizeIdx; }
    int latency() const { return N; }
    void reset();
    void setParams (const EngineParams& p) { prm = p; }
    // in / sc / out: array di numChannels campioni (sc = zeri se assente)
    void processSample (const float* in, const float* sc, float* out);

    DisplayData display;

private:
    struct Chan
    {
        std::vector<float> in, sc, acc, synthPhase;
        std::vector<Cpx> X, S, Y, H, R, Hs;
        float scNorm = 1.f;
        bool harmPrev = false;
    };

    void processFrame();
    void updatePitch();
    void processChannel (Chan& ch, bool first);
    float refineF0 (const float* mag, float F0, int nb, float binHz) const;
    void boxSmooth (const float* in, float* out, int nb, int r);
    void buildTables();

    double sr = 44100.0;
    int nch = 2, sizeIdx = 1, N = 2048, hop = 512, pos = 0, hopCount = 0;
    EngineParams prm;
    FFT ffts[3];
    std::vector<float> windows[3];
    std::vector<Cpx> fftBuf;
    std::vector<Chan> chans;
    PitchTracker pitchMain, pitchSc;

    // stato pitch (condiviso)
    float f0 = 0.f, f0s = 0.f, voiceAmt = 0.f;
    bool voicedS = false, scActive = false;
    float colorSemi = 0.f, meldSemi = 0.f, ratio = 1.f;
    int curNote = -1000;

    // scratch
    std::vector<float> magA, magB, envA, envB, tmpF, amp, dBv, envP, gain;
    std::vector<double> pre;
    std::vector<int> bandOf, dispLo, dispHi;
    int numBands = 1;
};

} // namespace sf
