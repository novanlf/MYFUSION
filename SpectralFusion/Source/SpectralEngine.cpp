#include "SpectralEngine.h"
#include <initializer_list>

namespace sf
{
//==============================================================================
void FFT::init (int n)
{
    N = n;
    tw.resize ((size_t) n / 2);
    rev.resize ((size_t) n);
    int lg = 0;
    while ((1 << lg) < n) ++lg;
    for (int i = 0; i < n / 2; ++i)
    {
        const double a = -2.0 * 3.14159265358979323846 * i / n;
        tw[(size_t) i] = { (float) std::cos (a), (float) std::sin (a) };
    }
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < lg; ++b)
            if (i & (1 << b)) r |= 1 << (lg - 1 - b);
        rev[(size_t) i] = r;
    }
}

void FFT::transform (Cpx* x, bool inverse) const
{
    for (int i = 0; i < N; ++i)
        if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);
    for (int len = 2; len <= N; len <<= 1)
    {
        const int half = len >> 1, step = N / len;
        for (int i = 0; i < N; i += len)
            for (int j = 0; j < half; ++j)
            {
                Cpx w = tw[(size_t) (j * step)];
                if (inverse) w.im = -w.im;
                const Cpx u = x[i + j];
                const Cpx v = x[i + j + half] * w;
                x[i + j] = u + v;
                x[i + j + half] = u - v;
            }
    }
}

//==============================================================================
void PitchTracker::prepare (double sampleRate)
{
    D = std::max (1, (int) std::lround (sampleRate / 12000.0));
    srD = sampleRate / D;
    tauMin = std::max (2, (int) (srD / 1200.0));
    tauMax = (int) (srD / 35.0) + 2;
    W = tauMax;
    S = W + tauMax;
    ring.assign ((size_t) S, 0.f);
    lin.assign ((size_t) S, 0.f);
    diff.assign ((size_t) tauMax + 1, 0.0);
    cm.assign ((size_t) tauMax + 1, 1.0);
    reset();
}

void PitchTracker::reset()
{
    std::fill (ring.begin(), ring.end(), 0.f);
    wr = 0; cnt = 0; acc = 0.f;
}

void PitchTracker::estimate (float& f0, float& conf, float& rms)
{
    double e = 0;
    for (int i = 0; i < S; ++i)
    {
        lin[(size_t) i] = ring[(size_t) ((wr + i) % S)];
        e += (double) lin[(size_t) i] * lin[(size_t) i];
    }
    rms = (float) std::sqrt (e / S);
    f0 = 0.f; conf = 0.f;
    if (rms < 2e-4f) return;

    for (int t = 1; t < tauMax; ++t)
    {
        double s = 0;
        for (int j = 0; j < W; ++j)
        {
            const double d = (double) lin[(size_t) j] - lin[(size_t) (j + t)];
            s += d * d;
        }
        diff[(size_t) t] = s;
    }
    cm[0] = 1.0;
    double run = 0;
    for (int t = 1; t < tauMax; ++t)
    {
        run += diff[(size_t) t];
        cm[(size_t) t] = run > 1e-20 ? diff[(size_t) t] * t / run : 1.0;
    }

    int best = -1;
    for (int t = tauMin; t < tauMax - 1; ++t)
        if (cm[(size_t) t] < 0.15)
        {
            while (t + 1 < tauMax - 1 && cm[(size_t) t + 1] < cm[(size_t) t]) ++t;
            best = t;
            break;
        }
    if (best < 0)
    {
        int m = tauMin;
        for (int t = tauMin; t < tauMax - 1; ++t)
            if (cm[(size_t) t] < cm[(size_t) m]) m = t;
        if (cm[(size_t) m] < 0.4) best = m; else return;
    }
    double tauRef = best;
    {
        const double s0 = cm[(size_t) best - 1], s1 = cm[(size_t) best], s2 = cm[(size_t) best + 1];
        const double den = s0 - 2 * s1 + s2;
        if (den > 1e-12) tauRef += std::clamp ((s0 - s2) / (2 * den), -1.0, 1.0);
    }
    f0 = (float) (srD / tauRef);
    conf = (float) std::clamp (1.0 - cm[(size_t) best], 0.0, 1.0);
}

//==============================================================================
namespace
{
constexpr uint16_t mk (std::initializer_list<int> l)
{
    uint16_t m = 0;
    for (int d : l) m = (uint16_t) (m | (1u << d));
    return m;
}
constexpr uint16_t kScales[5] = { mk ({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }), // Chromatic
                                  mk ({ 0, 2, 4, 5, 7, 9, 11 }),                // Major
                                  mk ({ 0, 2, 3, 5, 7, 8, 10 }),                // Natural Minor
                                  mk ({ 0, 2, 3, 5, 7, 8, 11 }),                // Harmonic Minor
                                  mk ({ 0, 2, 3, 5, 7, 9, 10 }) };              // Dorian

float curveShape (int type, float p, float focus)
{
    switch (type)
    {
        case 0: return p;
        case 1: return (std::exp (3.f * p) - 1.f) / (std::exp (3.f) - 1.f);
        case 2: return std::log (1.f + 9.f * p) / std::log (10.f);
        case 3: { const float d = (p - focus) / 0.15f; return std::exp (-0.5f * d * d); }
        default: { const float t = std::clamp ((p - (focus - 0.12f)) / 0.24f, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
    }
}

inline float saturate (float x) { return 0.5f * x + 0.5f * std::tanh (1.6f * x) / 1.6f; }
inline float wrapPhase (float p) { return p - kTwoPi * std::round (p / kTwoPi); }
} // namespace

//==============================================================================
void SpectralEngine::prepare (double sampleRate, int numChannels, int sizeIndex)
{
    sr = sampleRate;
    nch = std::clamp (numChannels, 1, 2);
    for (int i = 0; i < 3; ++i)
    {
        const int n = kSizes[i];
        ffts[i].init (n);
        windows[i].resize ((size_t) n);
        for (int j = 0; j < n; ++j)
            windows[i][(size_t) j] = 0.5f - 0.5f * (float) std::cos (2.0 * 3.14159265358979323846 * j / n);
    }
    fftBuf.assign (kMaxFFT, Cpx {});
    chans.clear();
    chans.resize ((size_t) nch);
    for (auto& c : chans)
    {
        c.in.assign (kMaxFFT, 0.f); c.sc.assign (kMaxFFT, 0.f); c.acc.assign (kMaxFFT, 0.f);
        c.synthPhase.assign (kMaxPartials + 4, 0.f);
        c.X.assign (kMaxBins, Cpx {}); c.S.assign (kMaxBins, Cpx {}); c.Y.assign (kMaxBins, Cpx {});
        c.H.assign (kMaxBins, Cpx {}); c.R.assign (kMaxBins, Cpx {}); c.Hs.assign (kMaxBins, Cpx {});
    }
    for (auto* v : { &magA, &magB, &envA, &envB, &tmpF }) v->assign (kMaxBins + 2, 0.f);
    for (auto* v : { &amp, &dBv, &envP, &gain }) v->assign (kMaxPartials + 4, 0.f);
    pre.assign (kMaxBins + 2, 0.0);
    bandOf.assign (kMaxBins, 0);
    dispLo.assign (kDisplayPoints, 1);
    dispHi.assign (kDisplayPoints, 1);
    pitchMain.prepare (sr);
    pitchSc.prepare (sr);
    for (int i = 0; i < kDisplayPoints; ++i)
    {
        display.in[i] = -120.f; display.out[i] = -120.f; display.env[i] = -120.f;
    }
    sizeIdx = -1;
    setSizeIndex (sizeIndex);
}

void SpectralEngine::setSizeIndex (int idx)
{
    idx = std::clamp (idx, 0, 2);
    sizeIdx = idx;
    N = kSizes[idx];
    hop = N / 4;
    buildTables();
    reset();
}

void SpectralEngine::buildTables()
{
    const int nb = N / 2 + 1;
    const float binHz = (float) sr / (float) N;
    numBands = 26;
    for (int k = 0; k < nb; ++k)
    {
        const float f = std::max (k * binHz, 60.f);
        bandOf[(size_t) k] = std::clamp ((int) std::floor (3.f * std::log2 (f / 60.f)), 0, numBands - 1);
    }
    for (int i = 0; i < kDisplayPoints; ++i)
    {
        const float e0 = 20.f * std::pow (1000.f, ((float) i - 0.5f) / (kDisplayPoints - 1));
        const float e1 = 20.f * std::pow (1000.f, ((float) i + 0.5f) / (kDisplayPoints - 1));
        const int lo = std::clamp ((int) std::floor (e0 / binHz), 1, nb - 1);
        dispLo[(size_t) i] = lo;
        dispHi[(size_t) i] = std::clamp ((int) std::floor (e1 / binHz), lo, nb - 1);
    }
}

void SpectralEngine::reset()
{
    for (auto& c : chans)
    {
        std::fill (c.in.begin(), c.in.end(), 0.f);
        std::fill (c.sc.begin(), c.sc.end(), 0.f);
        std::fill (c.acc.begin(), c.acc.end(), 0.f);
        std::fill (c.synthPhase.begin(), c.synthPhase.end(), 0.f);
        c.scNorm = 1.f;
        c.harmPrev = false;
    }
    pos = 0; hopCount = 0;
    pitchMain.reset(); pitchSc.reset();
    f0 = 0.f; f0s = 0.f; voiceAmt = 0.f; voicedS = false; scActive = false;
    colorSemi = 0.f; meldSemi = 0.f; ratio = 1.f; curNote = -1000;
}

//==============================================================================
void SpectralEngine::processSample (const float* in, const float* sc, float* out)
{
    float monoIn = 0.f, monoSc = 0.f;
    for (int c = 0; c < nch; ++c)
    {
        auto& ch = chans[(size_t) c];
        ch.in[(size_t) pos] = in[c];
        ch.sc[(size_t) pos] = sc[c];
        float y = ch.acc[(size_t) pos];
        ch.acc[(size_t) pos] = 0.f;
        if (prm.classic) y = saturate (y);
        out[c] = y;
        monoIn += in[c];
        monoSc += sc[c];
    }
    pitchMain.push (monoIn / (float) nch);
    pitchSc.push (monoSc / (float) nch);
    if (++pos == N) pos = 0;
    if (++hopCount == hop) { hopCount = 0; processFrame(); }
}

void SpectralEngine::processFrame()
{
    const int nb = N / 2 + 1, mask = N - 1;
    const float* w = windows[(size_t) sizeIdx].data();
    updatePitch();
    for (int c = 0; c < nch; ++c)
    {
        Chan& ch = chans[(size_t) c];
        for (int j = 0; j < N; ++j) fftBuf[(size_t) j] = { ch.in[(size_t) ((pos + j) & mask)] * w[j], 0.f };
        ffts[sizeIdx].transform (fftBuf.data(), false);
        for (int k = 0; k < nb; ++k) ch.X[(size_t) k] = fftBuf[(size_t) k];
        for (int j = 0; j < N; ++j) fftBuf[(size_t) j] = { ch.sc[(size_t) ((pos + j) & mask)] * w[j], 0.f };
        ffts[sizeIdx].transform (fftBuf.data(), false);
        for (int k = 0; k < nb; ++k) ch.S[(size_t) k] = fftBuf[(size_t) k];

        processChannel (ch, c == 0);

        for (int k = 0; k < nb; ++k)
        {
            Cpx y = ch.Y[(size_t) k];
            if (! (std::isfinite (y.re) && std::isfinite (y.im))) y = {};
            fftBuf[(size_t) k] = y;
        }
        for (int k = 1; k < N / 2; ++k) fftBuf[(size_t) (N - k)] = { fftBuf[(size_t) k].re, -fftBuf[(size_t) k].im };
        fftBuf[0].im = 0.f;
        fftBuf[(size_t) N / 2].im = 0.f;
        ffts[sizeIdx].transform (fftBuf.data(), true);
        const float scale = 1.f / (1.5f * (float) N);
        for (int j = 0; j < N; ++j) ch.acc[(size_t) ((pos + j) & mask)] += fftBuf[(size_t) j].re * w[j] * scale;
    }
}

//==============================================================================
void SpectralEngine::updatePitch()
{
    float f, cf, rms;
    pitchMain.estimate (f, cf, rms);
    bool v = f > 0.f && cf > 0.7f && rms > 3e-4f;
    if (v && voiceAmt > 0.5f && f0 > 0.f && std::fabs (std::log2 (f / f0)) > 0.4f && cf < 0.9f) v = false;
    if (v) f0 = f;
    voiceAmt += (v ? 0.6f : 0.35f) * ((v ? 1.f : 0.f) - voiceAmt);
    if (! v && voiceAmt < 0.01f) voiceAmt = 0.f;

    float fs, cs, rs;
    pitchSc.estimate (fs, cs, rs);
    scActive = rs > 1e-4f;
    voicedS = fs > 0.f && cs > 0.7f && rs > 3e-4f;
    if (voicedS) f0s = fs;

    const float alpha = prm.glideMs <= 1.f ? 1.f : 1.f - std::exp (-((float) hop / (float) sr) / (prm.glideMs * 0.001f));

    float colorTarget = 0.f;
    if (v && prm.color > 0.f && f0 > 0.f)
    {
        const float m = 69.f + 12.f * std::log2 (f0 / 440.f);
        const uint16_t sc = kScales[std::clamp (prm.scale, 0, 4)];
        auto inScale = [&] (int q) { return ((sc >> (((q - prm.key) % 12 + 12) % 12)) & 1) != 0; };
        const int r0 = (int) std::lround (m);
        int qb = r0;
        float best = 1e9f;
        for (int q = r0 - 6; q <= r0 + 6; ++q)
            if (inScale (q))
            {
                const float d = std::fabs ((float) q - m);
                if (d < best) { best = d; qb = q; }
            }
        int q = qb;
        if (curNote > -500 && inScale (curNote) && std::fabs (m - (float) curNote) <= best + 0.2f) q = curNote;
        curNote = q;
        colorTarget = ((float) q - m) * prm.color;
    }
    colorSemi += alpha * (colorTarget - colorSemi);

    float meldTarget = 0.f;
    if (v && voicedS && scActive && prm.meldY > 0.f && f0 > 0.f && f0s > 0.f)
    {
        float d = 12.f * std::log2 (f0s / f0);
        if (prm.meldFold) d -= 12.f * std::round (d / 12.f);
        meldTarget = std::clamp (d, -36.f, 36.f) * prm.meldY;
    }
    meldSemi += alpha * (meldTarget - meldSemi);

    const float st = colorSemi + meldSemi;
    ratio = std::fabs (st) < 0.004f ? 1.f : std::exp2 (st / 12.f);
}

float SpectralEngine::refineF0 (const float* mag, float F0, int nb, float binHz) const
{
    float f = F0;
    for (int n : { 2, 3, 4, 6, 8, 12, 16, 24, 32 })
    {
        const float sp = f / binHz, kc = (float) n * sp;
        if (kc + 3.f >= (float) (nb - 1) || sp < 2.5f) break;
        const float win = std::min (2.0f, 0.4f * sp);
        const int lo = (int) std::lround (kc - win), hi = (int) std::lround (kc + win);
        int kp = lo;
        for (int k = lo; k <= hi; ++k)
            if (mag[k] > mag[kp]) kp = k;
        if (kp <= 1 || kp >= nb - 2 || mag[kp] < mag[kp - 1] || mag[kp] < mag[kp + 1]) continue;
        const int h = std::max (2, (int) std::lround (0.5f * sp));
        if (kp - h < 1 || kp + h >= nb) continue;
        if (mag[kp] < 4.f * std::max (mag[kp - h], mag[kp + h])) continue; // il picco deve emergere dalle valli: altrimenti e' rumore
        const float a = std::log (mag[kp - 1] + 1e-12f), b = std::log (mag[kp] + 1e-12f), c = std::log (mag[kp + 1] + 1e-12f);
        const float den = a - 2.f * b + c;
        if (den >= 0.f) continue;
        const float delta = std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f);
        const float fn = ((float) kp + delta) * binHz / (float) n;
        if (std::fabs (fn - f) < 0.02f * f) f = fn;
    }
    return f;
}

void SpectralEngine::boxSmooth (const float* in, float* out, int nb, int r)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        const float* src = pass == 0 ? in : tmpF.data();
        float* dst = pass == 0 ? tmpF.data() : out;
        pre[0] = 0.0;
        for (int k = 0; k < nb; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + src[k];
        for (int k = 0; k < nb; ++k)
        {
            const int lo = std::max (0, k - r), hi = std::min (nb - 1, k + r);
            dst[k] = (float) ((pre[(size_t) hi + 1] - pre[(size_t) lo]) / (hi - lo + 1));
        }
    }
}

//==============================================================================
void SpectralEngine::processChannel (Chan& ch, bool first)
{
    const int nb = N / 2 + 1;
    const float binHz = (float) sr / (float) N;
    Cpx* X = ch.X.data(); Cpx* S = ch.S.data(); Cpx* Y = ch.Y.data();
    Cpx* H = ch.H.data(); Cpx* R = ch.R.data(); Cpx* Hs = ch.Hs.data();
    float* mag = magA.data();

    float eS = 0.f;
    for (int k = 0; k < nb; ++k)
    {
        mag[k] = magOf (X[k]);
        eS += S[k].re * S[k].re + S[k].im * S[k].im;
        Y[k] = X[k];
    }
    const bool haveSC = scActive && eS > 1e-8f;

    // ------------------------------------------------------------------ Stage A: scultura armonica
    float F0 = 0.f;
    const bool harmonicOn = voiceAmt > 0.02f && f0 > 0.f;
    bool harmRan = false;
    if (harmonicOn)
    {
        F0 = refineF0 (mag, f0, nb, binHz);
        const float spacing = F0 / binHz;
        const int nMax = std::min ((int) (0.47 * sr / F0), kMaxPartials - 2);
        if (nMax >= 1 && spacing > 1.0f)
        {
            harmRan = true;
            const bool cl = prm.classic;
            const float LW = cl ? std::clamp (0.5f * spacing, 2.f, 3.5f) : std::clamp (0.5f * spacing, 1.5f, 2.5f);
            float* ampv = amp.data();
            std::fill (amp.begin(), amp.begin() + nMax + 3, 0.f);
            for (int k = 1; k < nb; ++k)
            {
                const int n = std::max (1, (int) std::lround ((float) k / spacing));
                if (n > nMax) break;
                if (std::fabs ((float) k - (float) n * spacing) < LW) ampv[n] = std::max (ampv[n], mag[k]);
            }
            pre[0] = 0.0;
            for (int n = 1; n <= nMax; ++n)
            {
                dBv[(size_t) n] = 20.f * std::log10 (ampv[n] + 1e-9f);
                pre[(size_t) n] = pre[(size_t) n - 1] + dBv[(size_t) n];
            }
            const int hw = std::clamp ((int) std::ceil (120.f / F0), 2, 12);
            for (int n = 1; n <= nMax; ++n)
            {
                const int lo = std::max (n - hw, 1), hi = std::min (n + hw, nMax);
                envP[(size_t) n] = (float) ((pre[(size_t) hi] - pre[(size_t) lo - 1]) / (hi - lo + 1));
            }
            const float ratioF = std::exp2 (prm.shiftSt / 12.f);
            const bool doForm = std::fabs (prm.shiftSt) > 1e-3f || std::fabs (prm.shiftHz) > 0.5f;
            const float invLogRange = 1.f / std::log2 (16000.f / 50.f);
            for (int n = 1; n <= nMax; ++n)
            {
                const float fn = (float) n * F0;
                const float p = std::clamp (std::log2 (std::max (fn, 1.f) / 50.f) * invLogRange, 0.f, 1.f);
                float g = prm.emphAmt * 24.f * curveShape (prm.emphCurve, p, prm.emphFocus);
                if (prm.comp > 0.f) g += std::clamp (-prm.comp * 0.85f * (dBv[(size_t) n] - envP[(size_t) n]), -40.f, 12.f);
                if (n == 1) g += prm.fBoostDb; else g -= prm.root * 60.f;
                if (prm.split != 0.f)
                {
                    const bool odd = (n & 1) != 0;
                    const float f = odd ? (prm.split > 0.f ? 1.f - prm.split : 1.f) : (prm.split < 0.f ? 1.f + prm.split : 1.f);
                    g += 20.f * std::log10 (std::max (f, 1e-3f));
                }
                if (cl) g -= 2.4f * std::log10 ((float) n);
                if (doForm)
                {
                    const float fsrc = (fn - prm.shiftHz) / ratioF;
                    const float np = std::clamp (fsrc / F0, 1.f, (float) nMax);
                    const int i0 = (int) np, i1 = std::min (i0 + 1, nMax);
                    const float fr = np - (float) i0;
                    const float es = envP[(size_t) i0] * (1.f - fr) + envP[(size_t) i1] * fr;
                    g += std::clamp (es - envP[(size_t) n], -30.f, 30.f);
                }
                g = std::clamp (g, -90.f, 30.f);
                gain[(size_t) n] = std::pow (10.f, g * 0.05f);
            }

            const float floorLin = cl ? 0.02f : 1e-4f;
            const float resF = (1.f - prm.resynth) + prm.resynth * floorLin;
            for (int k = 0; k < nb; ++k)
            {
                float m = 0.f, g = 1.f;
                if (k > 0)
                {
                    const int n = std::max (1, (int) std::lround ((float) k / spacing));
                    if (n <= nMax)
                    {
                        const float d = std::fabs ((float) k - (float) n * spacing);
                        if (d < LW) { const float c = std::cos (0.5f * kPi * d / LW); m = c * c; g = gain[(size_t) n]; }
                    }
                }
                H[k] = X[k] * (m * g);
                R[k] = X[k] * ((1.f - m) * resF);
            }

            auto peakBin = [&] (int n)
            {
                const int kr = (int) std::lround ((float) n * spacing);
                int kp = std::clamp (kr, 1, nb - 2);
                for (int k = std::max (kr - 1, 1); k <= std::min (kr + 1, nb - 2); ++k)
                    if (mag[k] > mag[kp]) kp = k;
                return kp;
            };

            if (ratio == 1.f)
            {
                for (int n = 1; n <= nMax; ++n)
                {
                    if ((float) n * spacing > (float) (nb - 3)) break;
                    const Cpx xp = X[peakBin (n)];
                    ch.synthPhase[(size_t) n] = std::atan2 (xp.im, xp.re);
                }
                for (int k = 0; k < nb; ++k) Y[k] = H[k] + R[k];
            }
            else
            {
                for (int k = 0; k < nb; ++k) Hs[k] = {};
                const double adv = 6.283185307179586 * hop / sr;
                for (int n = 1; n <= nMax; ++n)
                {
                    const float kc = (float) n * spacing;
                    if (kc > (float) (nb - 3)) break;
                    const Cpx xp = X[peakBin (n)];
                    const float phIn = std::atan2 (xp.im, xp.re);
                    float& sp = ch.synthPhase[(size_t) n];
                    if (! ch.harmPrev) sp = phIn;
                    else sp = wrapPhase (sp + (float) (adv * (double) n * F0 * ratio));
                    const float th = sp - phIn;
                    const Cpx rot { std::cos (th), std::sin (th) };
                    const int s = (int) std::lround (kc * ratio - kc);
                    const int k0 = std::max (1, (int) std::ceil (kc - LW)), k1 = std::min (nb - 2, (int) std::floor (kc + LW));
                    for (int k = k0; k <= k1; ++k)
                    {
                        if (std::max (1, (int) std::lround ((float) k / spacing)) != n) continue;
                        const int kk = k + s;
                        if (kk < 1 || kk > nb - 2) continue;
                        Hs[kk] = Hs[kk] + H[k] * rot;
                    }
                }
                for (int k = 0; k < nb; ++k) Y[k] = R[k] + Hs[k];
            }
            ch.harmPrev = true;
            if (voiceAmt < 0.999f)
                for (int k = 0; k < nb; ++k) Y[k] = X[k] + (Y[k] - X[k]) * voiceAmt;
        }
    }
    if (! harmRan) ch.harmPrev = false;

    // ------------------------------------------------------------------ Stage B: MELD (fusione col sidechain)
    const float x = prm.meldX;
    if (haveSC && x > 0.001f)
    {
        float eY = 0.f;
        for (int k = 0; k < nb; ++k) eY += Y[k].re * Y[k].re + Y[k].im * Y[k].im;
        const float tgt = std::clamp (std::sqrt ((eY + 1e-12f) / (eS + 1e-12f)), 0.01f, 100.f);
        ch.scNorm += 0.3f * (tgt - ch.scNorm);
        const float nrm = ch.scNorm;
        auto gateMode = [&]
        {
            float meanS = 0.f;
            for (int k = 0; k < nb; ++k) meanS += magOf (S[k]) * nrm;
            meanS /= (float) nb;
            for (int k = 0; k < nb; ++k)
            {
                const float gt = std::clamp (magOf (S[k]) * nrm / (2.f * meanS + 1e-9f), 0.f, 1.f);
                Y[k] = Y[k] * ((1.f - x) + x * gt);
            }
        };
        switch (prm.meldMode)
        {
            case 0: // Envelope: trasferisce l'inviluppo spettrale (timbro/formanti) del sidechain
            {
                const int r = std::max (2, F0 > 0.f ? (int) std::lround (F0 / binHz) : 6);
                for (int k = 0; k < nb; ++k) magB[(size_t) k] = magOf (Y[k]);
                boxSmooth (magB.data(), envA.data(), nb, r);
                for (int k = 0; k < nb; ++k) magB[(size_t) k] = magOf (S[k]);
                boxSmooth (magB.data(), envB.data(), nb, r);
                for (int k = 0; k < nb; ++k)
                    Y[k] = Y[k] * std::pow (std::clamp ((envB[(size_t) k] + 1e-9f) / (envA[(size_t) k] + 1e-9f), 0.02f, 50.f), x);
                break;
            }
            case 1: // Cross Synth
                for (int k = 0; k < nb; ++k)
                {
                    const float mY = magOf (Y[k]), mS = magOf (S[k]) * nrm;
                    const float m = std::pow (mY + 1e-9f, 1.f - x) * std::pow (mS + 1e-9f, x);
                    const float ms = magOf (S[k]);
                    const Cpx u = mY > 1e-9f ? Y[k] * (1.f / mY) : (ms > 1e-9f ? S[k] * (1.f / ms) : Cpx { 1.f, 0.f });
                    Y[k] = u * m;
                }
                break;
            case 2: gateMode(); break;
            case 3: // Spectral Max
                for (int k = 0; k < nb; ++k)
                {
                    const Cpx s = S[k] * nrm;
                    if (magOf (s) > magOf (Y[k])) Y[k] = Y[k] + (s - Y[k]) * x;
                }
                break;
            case 4: // Spectral Min
                for (int k = 0; k < nb; ++k)
                {
                    const float g = std::min (1.f, (2.f * magOf (S[k]) * nrm + 1e-9f) / (magOf (Y[k]) + 1e-9f));
                    Y[k] = Y[k] * std::pow (g, x);
                }
                break;
            case 5: // Ducking
                for (int k = 0; k < nb; ++k)
                {
                    const float mS = magOf (S[k]) * nrm, mY = magOf (Y[k]);
                    Y[k] = Y[k] * (1.f - x * mS / (mS + mY + 1e-9f));
                }
                break;
            case 6: // Phase Swap
                for (int k = 0; k < nb; ++k)
                {
                    const float mY = magOf (Y[k]), mS = magOf (S[k]);
                    if (mY < 1e-9f || mS < 1e-9f) continue;
                    Cpx u = (Y[k] * (1.f / mY)) * (1.f - x) + (S[k] * (1.f / mS)) * x;
                    const float mu = magOf (u);
                    if (mu > 1e-9f) Y[k] = u * (mY / mu);
                }
                break;
            case 7: // Spectral Add
                for (int k = 0; k < nb; ++k) Y[k] = Y[k] + S[k] * x;
                break;
            case 8: // Band Vocoder (terzi d'ottava)
            {
                double eYb[32] = {}, eSb[32] = {};
                for (int k = 0; k < nb; ++k)
                {
                    const int b = bandOf[(size_t) k];
                    eYb[b] += (double) Y[k].re * Y[k].re + (double) Y[k].im * Y[k].im;
                    eSb[b] += (double) S[k].re * S[k].re + (double) S[k].im * S[k].im;
                }
                float gb[32];
                for (int b = 0; b < numBands; ++b)
                    gb[b] = std::pow (std::clamp ((float) std::sqrt ((eSb[b] + 1e-12) / (eYb[b] + 1e-12)), 0.03f, 30.f), x);
                for (int k = 0; k < nb; ++k) Y[k] = Y[k] * gb[bandOf[(size_t) k]];
                break;
            }
            default: // Harmonic Mask: tiene del main solo le armoniche del sidechain
                if (voicedS && f0s > 0.f)
                    for (int k = 0; k < nb; ++k)
                    {
                        float c = 0.5f + 0.5f * std::cos (kTwoPi * (float) k * binHz / f0s);
                        c *= c;
                        Y[k] = Y[k] * ((1.f - x) + x * std::max (0.02f, c));
                    }
                else
                    gateMode();
                break;
        }
    }

    // ------------------------------------------------------------------ Preserve Low End (crossover a fase zero nel dominio spettrale)
    if (prm.lowCutHz > 0.f)
    {
        const float fc = prm.lowCutHz;
        for (int k = 0; k < nb; ++k)
        {
            const float f = (float) k * binHz;
            if (f >= 1.25f * fc) break;
            const float w = f < 0.75f * fc ? 1.f : 0.5f + 0.5f * std::cos (kPi * (f - 0.75f * fc) / (0.5f * fc));
            Y[k] = Y[k] + (X[k] - Y[k]) * w;
        }
    }

    // ------------------------------------------------------------------ Dati per l'analizzatore (solo canale 0)
    if (first)
    {
        boxSmooth (mag, envA.data(), nb, std::max (2, F0 > 0.f ? (int) std::lround (F0 / binHz) : 4));
        const float sc4 = 4.f / (float) N;
        for (int i = 0; i < kDisplayPoints; ++i)
        {
            float mi = 0.f, mo = 0.f, me = 0.f;
            for (int k = dispLo[(size_t) i]; k <= dispHi[(size_t) i]; ++k)
            {
                mi = std::max (mi, mag[k]);
                mo = std::max (mo, magOf (Y[k]));
                me = std::max (me, envA[(size_t) k]);
            }
            display.in[i].store (20.f * std::log10 (mi * sc4 + 1e-9f), std::memory_order_relaxed);
            display.out[i].store (20.f * std::log10 (mo * sc4 + 1e-9f), std::memory_order_relaxed);
            display.env[i].store (20.f * std::log10 (me * sc4 + 1e-9f), std::memory_order_relaxed);
        }
        display.f0.store (harmonicOn ? F0 : 0.f);
        display.f0Sc.store (voicedS && scActive ? f0s : 0.f);
        display.voiced.store (voiceAmt);
    }
}

} // namespace sf
