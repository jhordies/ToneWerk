// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// engine.cpp - Clavinet D6 physical model engine implementation
//
// Modal stage: ported from rhodes-tines/instruments/clavinet.c (23-iteration calibration).
// DWG stage: Gabrielli et al. 2013 "Digital waveguide synthesis of the Clavinet"
//   EURASIP Journal on Advances in Signal Processing 2013:103 (CC BY).
//
// No allocations, frees or locks on the audio thread.
// Compile with -fno-fast-math: IEEE arithmetic required.
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__FAST_MATH__) || defined(__ASSOCIATIVE_MATH__)
#error "engine.cpp needs IEEE arithmetic: compile with -fno-fast-math"
#endif

namespace pmp {

// ============================================================================
// Allpass section  (from DWG piano embryo, engine/piano/src/core/engine.cpp)
// ============================================================================

struct AllpassSection {
    double a = 0, x1 = 0, y1 = 0;

    void init(double coeff) { a = coeff; x1 = y1 = 0.0; }

    double tick(double x) {
        double y = a * x + x1 - a * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

// Solve for the allpass coefficient that produces the inharmonicity B at f0 (Hz),
// sample rate fs, using N allpass stages.  Returns 0 when B is negligible.
static double allpassDispersionCoeff(double B, double f0, double fs, int N);

// ============================================================================
// Delay line  (from DWG piano embryo — power-of-two ring buffer)
// ============================================================================

static constexpr int kDelayMask = kMaxDelay - 1;
static_assert((kMaxDelay & (kMaxDelay - 1)) == 0, "kMaxDelay must be a power of two");

struct DelayLine {
    float buf[kMaxDelay] = {};
    int   writePos = 0;
    int   len = 0;
    float frac = 0.0f;

    void init(double delaySamples)
    {
        len      = int(delaySamples);
        frac     = float(delaySamples - double(len));
        writePos = 0;
        std::memset(buf, 0, sizeof buf);
    }

    void write(float x)
    {
        buf[writePos] = x;
        writePos = (writePos + 1) & kDelayMask;
    }

    // read at fractional tap from write head
    float read(int intTap, float fracTap) const
    {
        const float x0 = buf[(writePos - intTap)     & kDelayMask];
        const float x1 = buf[(writePos - intTap - 1) & kDelayMask];
        return x0 + fracTap * (x1 - x0);
    }

    float read() const { return read(len, frac); }

    void setDelay(double delaySamples)
    {
        len  = int(delaySamples);
        frac = float(delaySamples - double(len));
    }
};

// ============================================================================
// 2-pole resonator (modal string partials, beating EQs)
// ============================================================================

struct Resonator2 {
    double c = 0, r = 0, a = 0, b = 0;

    void setup(double freq, double tau, double fs)
    {
        c = std::cos(2.0 * kPi * freq / fs);
        r = std::exp(-1.0 / (tau * fs));
        a = b = 0.0;
    }

    // Seed to steady-state amplitude by pre-running one full period.
    // Starting from a=A*r*sin(w), b=0 (prototype approach), advance the
    // recurrence for N = round(fs/freq) steps so the resonator is already
    // at full amplitude on the first real tick — avoids the near-silence
    // at note-on that makes the thwack noise audible as a bare click.
    void seed(double amp, double freq, double fs)
    {
        double w = 2.0 * kPi * freq / fs;
        a = amp * r * std::sin(w);
        b = 0.0;
        int N = int(std::round(fs / freq));
        for (int i = 0; i < N; ++i) tick();
        // rescale to requested amplitude (r^N decay over one period)
        double rN = std::pow(r, double(N));
        if (rN > 1e-9) { a /= rN; b /= rN; }
    }

    double tick(double in = 0.0)
    {
        double out = in + 2.0 * r * c * a - r * r * b;
        b = a;
        a = out;
        return out;
    }
};

// ============================================================================
// Loss filter coefficient calculation  (Bank 2000 / Bensa JASA 2003)
// (copied from DWG piano embryo)
// ============================================================================

static void lossCoeffs(double T60_dc, double T60_1khz, double f0, double sr,
                       float& out_b0, float& out_a1)
{
    double g_dc = std::pow(10.0, -3.0 / (T60_dc   * f0));
    double g_1k = std::pow(10.0, -3.0 / (T60_1khz * f0));
    if (g_dc > 1.0 - 1e-9) g_dc = 1.0 - 1e-9;
    if (g_1k < 1e-9)       g_1k = 1e-9;
    if (g_1k > g_dc)       g_1k = g_dc * 0.99;

    const double w1k = 2.0 * kPi * 1000.0 / sr;
    const double c   = std::cos(w1k);
    const double R   = g_dc / g_1k;
    const double R2  = R * R;
    const double A   = R2 - 1.0;
    const double B   = -2.0 * (R2 - c);
    const double C   = R2 - 1.0;

    double a1 = 0.0, b0 = g_dc;
    if (std::fabs(A) > 1e-12) {
        double disc = B * B - 4.0 * A * C;
        if (disc < 0.0) disc = 0.0;
        const double r1 = (-B + std::sqrt(disc)) / (2.0 * A);
        const double r2 = (-B - std::sqrt(disc)) / (2.0 * A);
        if      (r1 >= 0.0 && r1 < 1.0) a1 = r1;
        else if (r2 >= 0.0 && r2 < 1.0) a1 = r2;
        else                             a1 = (std::fabs(r1) < std::fabs(r2)) ? r1 : r2;
        if (a1 >= 1.0) a1 = 1.0 - 1e-6;
        if (a1 < 0.0)  a1 = 0.0;
        b0 = g_dc * (1.0 - a1);
    }
    out_b0 = float(b0);
    out_a1 = float(a1);
}

// ============================================================================
// Allpass dispersion coefficient solver  (from DWG piano embryo)
// ============================================================================

static double allpassSectionPhase(double a, double w)
{
    const double cw = std::cos(w), sw = std::sin(w);
    const double re_num = a + cw,         im_num = -sw;
    const double re_den = 1.0 + a * cw,  im_den = -a * sw;
    return std::atan2(im_num * re_den - re_num * im_den,
                      re_num * re_den + im_num * im_den);
}

static double allpassResonantFreq(double a, int N, double dl, double f0, double fs, int n)
{
    const double target = -2.0 * kPi * double(n);
    double w_lo = 2.0 * kPi * double(n) * f0 / fs * 0.70;
    double w_hi = 2.0 * kPi * double(n) * f0 / fs * 1.30;

    auto phi = [&](double w) {
        return -w * dl + double(N) * allpassSectionPhase(a, w);
    };

    if (phi(w_lo) < target) w_lo = 2.0 * kPi * double(n) * f0 / fs * 0.10;
    if (phi(w_hi) > target) w_hi = 2.0 * kPi * double(n) * f0 / fs * 1.90;
    if (phi(w_lo) < target || phi(w_hi) > target) return 0.0;

    for (int k = 0; k < 64; ++k) {
        double w_mid = 0.5 * (w_lo + w_hi);
        if (phi(w_mid) > target) w_lo = w_mid; else w_hi = w_mid;
        if ((w_hi - w_lo) < 1e-10) break;
    }
    return 0.5 * (w_lo + w_hi) * fs / (2.0 * kPi);
}

static double allpassDispersionCoeff(double B, double f0, double fs, int N)
{
    if (B <= 0.0 || f0 <= 0.0 || N <= 0) return 0.0;
    double kd = std::floor(fs / (2.0 * f0));
    if (kd < 1.0) return 0.0;
    double n_target = (kd < 8.0) ? kd : 8.0;
    while (n_target > 1.0 && n_target * f0 > 0.45 * fs) n_target -= 1.0;

    const double target_cents = 600.0 * std::log(1.0 + B * n_target * n_target) / std::log(2.0);

    double a_lo = -0.9, a_hi = 0.0, a_mid = -0.45;
    for (int iter = 0; iter < 50; ++iter) {
        a_mid = 0.5 * (a_lo + a_hi);
        const double gd_dc = double(N) * (1.0 - a_mid) / (1.0 + a_mid);
        const double dl    = fs / f0 - gd_dc;
        if (dl <= 0.0) { a_lo = a_mid; continue; }

        const double fn = allpassResonantFreq(a_mid, N, dl, f0, fs, int(n_target));
        const double f1 = allpassResonantFreq(a_mid, N, dl, f0, fs, 1);
        if (fn <= 0.0 || f1 <= 0.0) { a_lo = a_mid; continue; }

        const double cents = 1200.0 * std::log(fn / (n_target * f1)) / std::log(2.0);
        if (cents < target_cents) a_hi = a_mid; else a_lo = a_mid;
        if ((a_hi - a_lo) < 1e-7) break;
    }
    if (a_mid > 0.0)  a_mid = 0.0;
    if (a_mid < -0.9) a_mid = -0.9;
    return a_mid;
}

// ============================================================================
// Noise helper (xorshift32)
// ============================================================================

static inline float xrand(uint32_t& rng)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return float(int32_t(rng)) * (1.0f / 2147483648.0f);
}

// ============================================================================
// Biquad filter (tone switches, beating EQs)
// ============================================================================

struct Biquad {
    float b0=0, b1=0, b2=0, a1=0, a2=0;
    float x1=0, x2=0, y1=0, y2=0;

    float tick(float x)
    {
        float y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2;
        x2=x1; x1=x; y2=y1; y1=y;
        return y;
    }
};

// ============================================================================
// ClavVoice — one sounding note
// ============================================================================

struct Engine::ClavVoice {
    // --- modal string resonators (6 partials × 2 pickups) --------------------
    Resonator2 upRes[kNumPartials];   // upper pickup resonators
    Resonator2 loRes[kNumPartials];   // lower pickup resonators

    // per-partial damper state
    double pdamp[kNumPartials] = {};  // 1=open, 0=muted
    double damp_lp = 0;               // lowpass for damper-thud noise
    double damp_env = 0;              // release progress
    double damp_rate = 0;             // per-sample mute increment

    // --- rubber-tip contact thud: single decaying impulse, bandpass filtered --
    // A short exponential decay (not a sustained noise burst) avoids a bare
    // click transient that is audible before/after the string tone.
    double thudEnv  = 0;    // exponential envelope, set at note-on
    double thudDecay = 0;   // per-sample decay coefficient
    double thudLp   = 0;    // one-pole LP ~3 kHz (rubber softness)
    double thudHp   = 0;    // one-pole HP ~800 Hz (removes DC thump)

    // --- cross-partial beating ------------------------------------------------
    double beatPhase[kNumPartials] = {};
    double beatRate[kNumPartials]  = {};

    // --- brightness sag -------------------------------------------------------
    double sagEnv[kNumPartials]  = {};
    double sagRate = 0;

    // --- pitch glide ----------------------------------------------------------
    double glideOffset = 0;
    double glideRate   = 0;
    double upW[kNumPartials] = {};  // base angular frequency per partial

    // --- DWG stage (populated by initVoiceDwg) --------------------------------
    bool   dwgActive = false;
    DelayLine      string_;
    AllpassSection disp[kMaxDisp];
    float  lossB0 = 0, lossA1 = 0, lossZ = 0;

    // Ripple filter (Gabrielli eq. 3–4)
    int    rippleR = 0;              // R = round(Rrate * Ls)
    float  rippleR_coeff = 0;        // r ∈ [-0.006, -0.001]
    // Main tap reads at full loop length L; ripple tap at R; y = y_L + r * y_R

    // Polynomial excitation pulse (Gabrielli eq. 6–7)
    // Coefficients: [-2.69e-8, 2.53e-6, -9.54e-5, 1.74e-3, -1.44e-2, 4.50e-2, -3.50e-2]
    bool   excitePending = false;
    int    exciteSamples = 0;        // remaining injection samples
    int    exciteTotal   = 0;        // total pulse length N = fs*d/v
    float  exciteScale   = 0;        // velocity-derived amplitude scale

    // Tone-switch biquads (Gabrielli Table 3)
    // 4 biquads, one per switch; each can be bypassed
    Biquad toneBiquad[4];
    bool   toneBypass[4] = { true, true, true, true };

    // --- voice state ----------------------------------------------------------
    bool   active    = false;
    bool   releasing = false;
    int    midiNote  = 0;
    double freq      = 0.0;
    double vel       = 0.0;
};

// ============================================================================
// Tone-switch biquad design (Gabrielli 2013 Table 3)
// RC/RLC analog prototype → bilinear transform at 44.1 kHz
// ============================================================================

static void designToneBiquad(int switchIdx, double fs,
                              Biquad& bq)
{
    // Analog component values from the paper:
    // 0=Soft: R=30kΩ, C=0.1μF  (simple RC lowpass)
    // 1=Medium: R=10kΩ, C=15nF, L=2H  (RLC bandpass characteristic)
    // 2=Treble: C=4.7nF  (high-pass RC, R=output impedance ~1kΩ)
    // 3=Brilliant: C=1nF (high-pass RC)
    //
    // We use first-order bilinear transforms for RC filters and second-order
    // for the RLC.  The switches are chained in the analog domain; here each
    // is an independent biquad that can be bypassed.

    const double wd = 2.0 * fs;  // bilinear pre-warp denominator

    switch (switchIdx) {
    case 0: { // Soft: RC lowpass, R=30k, C=0.1μF → fc ≈ 53 Hz
        double fc = 1.0 / (2.0 * kPi * 30000.0 * 0.1e-6);
        double K  = fc / fs;
        double K2 = K * K;
        double norm = 1.0 + 2.0 * K + K2;  // unused — first-order
        // first-order lowpass: H(s)=1/(1+s/wc) → bilinear
        double wc = 2.0 * kPi * fc;
        double T  = 1.0 / fs;
        double n  = wc * T / 2.0;
        bq.b0 = float(n / (1.0 + n));
        bq.b1 = bq.b0;
        bq.b2 = 0;
        bq.a1 = float(-(1.0 - n) / (1.0 + n));
        bq.a2 = 0;
        (void)K2; (void)norm;
        break;
    }
    case 1: { // Medium: RLC, R=10k, C=15nF, L=2H → bandpass
        double R = 10000.0, C = 15e-9, L = 2.0;
        double wn = 1.0 / std::sqrt(L * C);
        double Q  = R * std::sqrt(C / L);
        // Second-order bandpass: H(s) = (s/wn/Q) / (1 + s/wn/Q + (s/wn)^2)
        // Bilinear transform: K = wn/fs * tan(π*fc/fs)^-1 (pre-warped)
        double fc_hz = wn / (2.0 * kPi);
        double K     = std::tan(kPi * fc_hz / fs);
        double norm  = K * K + K / Q + 1.0;
        bq.b0 = float(K / Q / norm);
        bq.b1 = 0.0f;
        bq.b2 = float(-K / Q / norm);
        bq.a1 = float(2.0 * (K * K - 1.0) / norm);
        bq.a2 = float((K * K - K / Q + 1.0) / norm);
        (void)wd;
        break;
    }
    case 2: { // Treble: RC highpass, C=4.7nF, R≈10k (source impedance)
        double fc = 1.0 / (2.0 * kPi * 10000.0 * 4.7e-9);
        double wc = 2.0 * kPi * fc;
        double T  = 1.0 / fs;
        double n  = wc * T / 2.0;
        bq.b0 = float(1.0 / (1.0 + n));
        bq.b1 = float(-1.0 / (1.0 + n));
        bq.b2 = 0;
        bq.a1 = float(-(1.0 - n) / (1.0 + n));
        bq.a2 = 0;
        (void)wd;
        break;
    }
    case 3: { // Brilliant: RC highpass, C=1nF, R≈10k
        double fc = 1.0 / (2.0 * kPi * 10000.0 * 1e-9);
        double wc = 2.0 * kPi * fc;
        double T  = 1.0 / fs;
        double n  = wc * T / 2.0;
        bq.b0 = float(1.0 / (1.0 + n));
        bq.b1 = float(-1.0 / (1.0 + n));
        bq.b2 = 0;
        bq.a1 = float(-(1.0 - n) / (1.0 + n));
        bq.a2 = 0;
        (void)wd;
        break;
    }
    default: bq.b0 = 1.0f; bq.b1 = bq.b2 = bq.a1 = bq.a2 = 0.0f; break;
    }
}

// ============================================================================
// String partial frequencies with register-dependent inharmonicity
// (ported from clavinet.c string_freqs())
// ============================================================================

static void stringFreqs(double f0, double outFreqs[kNumPartials])
{
    // key_pos: 0=C1 (32.7 Hz), 1=C6 (1046.5 Hz)
    double key_pos = std::log(f0 / 32.7) / std::log(1046.5 / 32.7);
    key_pos = std::max(0.0, std::min(1.0, key_pos));
    // B: 0.0000421 at C1 → 0.000126 at C6 (calibrated vs Pianoteq ref)
    double B = 0.0000421 * std::pow(3.0, key_pos);
    for (int k = 0; k < kNumPartials; ++k) {
        int n = k + 1;
        outFreqs[k] = double(n) * f0 * std::sqrt(1.0 + B * double(n * n));
    }
}

// ============================================================================
// Voice initialisation
// ============================================================================

void Engine::initVoice(ClavVoice& v, int note, float velocity)
{
    const double freq    = double(params_.a4) * std::pow(2.0, (note - 69.0) / 12.0);
    const double vel01   = double(velocity) / 127.0;
    const double sr      = fs_;
    const int    kidx    = keyIndex(note);

    std::memset(&v, 0, sizeof v);
    v.active    = true;
    v.releasing = false;
    v.midiNote  = note;
    v.freq      = freq;
    v.vel       = vel01;

    // key position: 0=C1, 1=C6 (for T60 and register tilt)
    double key_pos = std::log(freq / 32.7) / std::log(1046.5 / 32.7);
    key_pos = std::max(0.0, std::min(1.0, key_pos));

    double freqs[kNumPartials];
    stringFreqs(freq, freqs);

    // --- rubber-tip contact thud: exponential decay ~1.5–3 ms -----------
    // Harder/faster key → shorter, brighter contact. Modeled as a single
    // exponential burst through a bandpass (LP ~3 kHz, HP ~800 Hz) so the
    // thud energy decays together with the string onset — no separate noise.
    {
        double decay_ms = 1.5 + 2.0 * (1.0 - vel01);  // 1.5 ms hard → 3.5 ms soft
        v.thudDecay = std::exp(-1.0 / (decay_ms * 0.001 * sr));
        v.thudEnv   = double(params_.hammerNoise) * (0.6 + 0.4 * vel01) * 0.08;
        v.thudLp    = 0.0;
        v.thudHp    = 0.0;
    }

    // --- modal resonator setup (Stage 1) --------------------------------
    double tau_fund = params_.tauFundBass
                    + (params_.tauFundTreble - params_.tauFundBass) * key_pos;
    double tau_ktrack = 1.0 - params_.tauKeyTrack * key_pos;

    // upper pickup: sin(n*pi*x/L) amplitude, comb-normalised to P1
    double p1_up = std::fabs(std::sin(kPi * Params::kPickupUpper));
    if (p1_up < 1e-6) p1_up = 1e-6;
    double p1_lo = std::fabs(std::sin(kPi * Params::kPickupLower));
    if (p1_lo < 1e-6) p1_lo = 1e-6;

    double tone = double(params_.tone);
    static constexpr double kToneW[kNumPartials] = { 0.0, 0.3, 0.6, 0.9, 1.1, 1.3 };

    double vel_amp = 0.015 * std::pow(vel01, 0.5);

    for (int k = 0; k < kNumPartials; ++k) {
        int    n       = k + 1;
        double tau_k   = tau_fund * params_.tauBase[k] * tau_ktrack;
        double reg_tilt = 1.0 + (key_pos - 0.4) * 0.3 * double(k);
        reg_tilt = std::max(0.3, std::min(2.0, reg_tilt));

        double vel_shape = 0.8 + 0.4 * vel01 + 0.2 * vel01 * vel01 * (k > 1 ? 1.0 : 0.0);
        double tone_tilt_up = std::max(0.1, 1.0 + tone * (0.4 * k - 0.2));
        double tone_tilt_lo = std::max(0.1, 1.0 + tone * (0.35 * k - 0.15));

        double comb_up = std::fabs(std::sin(double(n) * kPi * Params::kPickupUpper)) / p1_up;
        double comb_lo = std::fabs(std::sin(double(n) * kPi * Params::kPickupLower)) / p1_lo;

        double amp_up = vel_amp * comb_up * vel_shape * tone_tilt_up * reg_tilt
                       * params_.partialWUpper[k];
        double amp_lo = vel_amp * comb_lo * vel_shape * tone_tilt_lo * reg_tilt
                       * params_.partialWLower[k];

        v.upRes[k].setup(freqs[k], tau_k,       sr);
        v.loRes[k].setup(freqs[k], tau_k * 1.1, sr);  // lower pickup: slightly longer sustain

        // Seed for immediate full-amplitude output
        v.upRes[k].seed(amp_up, freqs[k], sr);
        v.loRes[k].seed(amp_lo, freqs[k], sr);

        v.pdamp[k]      = 1.0;
        v.upW[k]        = 2.0 * kPi * freqs[k] / sr;

        // cross-partial beating
        v.beatPhase[k]  = double(k) * kPi / kNumPartials;
        v.beatRate[k]   = 2.0 * kPi * (0.15 + k * 0.07) / sr;

        // brightness sag
        v.sagEnv[k]     = 1.0 + vel01 * 0.25 * double(k) / (kNumPartials - 1);

        (void)kToneW;  // used in render loop
    }

    v.sagRate = std::exp(-1.0 / (0.25 * sr));

    // pitch glide
    v.glideOffset = vel01 * 0.00025;
    v.glideRate   = std::exp(-1.0 / (0.04 * sr));

    // --- DWG stage (Stage 2) — only used when dwgActive is true --------
    // DWG parameters computed from the Gabrielli 2013 B table in params_
    {
        const double B_val = params_.B[kidx];
        const double f0    = freq;

        // Delay line length (integer + fractional)
        double loop_samples = sr / f0;
        // Allpass dispersion group delay at DC eats some of the loop length
        double acoeff = allpassDispersionCoeff(B_val, f0, sr, kMaxDisp);
        double gd_dc  = double(kMaxDisp) * (1.0 - acoeff) / (1.0 + acoeff);
        double dl     = loop_samples - gd_dc;
        if (dl < 4.0) dl = 4.0;

        v.string_.init(dl);
        for (int i = 0; i < kMaxDisp; ++i) v.disp[i].init(acoeff);

        // Per-sample loss filter: one-pole IIR applied every sample in the DWG loop.
        // lossCoeffs computes a per-period (once-per-loop) filter; for per-sample use
        // we scale the T60 by loop_samples so that g_dc = pow(10, -3/(T60_dc * sr)).
        double t60_dc  = tau_fund       * loop_samples;
        double t60_1k  = tau_fund * params_.tauBase[1] * tau_ktrack * loop_samples;
        lossCoeffs(t60_dc, t60_1k, f0, sr, v.lossB0, v.lossA1);
        v.lossZ = 0.0f;

        // Ripple filter (Gabrielli §3.1 eq. 3–4)
        // Rrate random in [1/3, 1/2], r random in [-0.006, -0.001]
        uint32_t seed = uint32_t(note) * 2654435761u ^ rng_;
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        double rrate = 1.0/3.0 + (1.0/6.0) * (double(seed & 0xFFFF) / 65535.0);
        v.rippleR = std::max(1, int(std::round(rrate * dl)));
        seed ^= seed << 13; seed ^= seed >> 17;
        v.rippleR_coeff = float(-0.001 - 0.005 * (double(seed & 0xFFFF) / 65535.0));

        // Polynomial excitation pulse (Gabrielli §3.2)
        // Pulse length N = fs * d / v, where d=string_depth, v=tangent_speed
        // Approximation: N ≈ 0.5 * loop_samples * (1 - 0.4*vel01) (calibrated)
        int N_pulse = std::max(4, int(0.5 * loop_samples * (1.0 - 0.4 * vel01)));
        v.exciteTotal   = N_pulse;
        v.exciteSamples = N_pulse;
        v.excitePending = true;
        v.exciteScale   = float(vel_amp * 0.8 / vel01);  // calibrated injection level

        // Tone-switch biquads (Gabrielli Table 3)
        for (int i = 0; i < 4; ++i) designToneBiquad(i, sr, v.toneBiquad[i]);
        v.toneBypass[0] = !params_.toneSoft;
        v.toneBypass[1] = !params_.toneMedium;
        v.toneBypass[2] = !params_.toneTreble;
        v.toneBypass[3] = !params_.toneBrilliant;

        // DWG stage disabled: the modal resonator stage already produces calibrated sound.
        // The DWG loop needs further work before it can safely replace the modal stage.
        v.dwgActive = false;
    }
}

// ============================================================================
// Voice rendering — one sample (called from process loop)
// ============================================================================

void Engine::renderVoice(ClavVoice& v, float& outL, float& outR)
{
    // --- rubber-tip contact thud: exponential decay, bandpass filtered ---
    // LP ~3 kHz (rubber softness), HP ~800 Hz (no DC). Decays together with
    // the string onset so the attack is a cohesive percussive transient.
    double strike_noise = 0.0;
    if (v.thudEnv > 1e-7) {
        // LP coeff for ~3 kHz at 44.1 kHz: 1 - exp(-2π*3000/44100) ≈ 0.350
        // HP coeff for ~800 Hz at 44.1 kHz: 1 - exp(-2π*800/44100) ≈ 0.113
        double impulse = v.thudEnv;
        v.thudLp += 0.350 * (impulse - v.thudLp);
        v.thudHp += 0.113 * (v.thudLp - v.thudHp);
        strike_noise = v.thudLp - v.thudHp;
        v.thudEnv *= v.thudDecay;
    }

    double upper_sum = 0.0, lower_sum = 0.0;

    if (v.dwgActive) {
        // ================================================================
        // Stage 2: DWG loop
        // ================================================================

        // --- DWG string loop ---------------------------------------------
        // Main feedback tap: full loop length (Gabrielli eq. 3)
        // Ripple tap: partial reflection at position R from nut (Gabrielli eq. 3–4)
        // y = y_main + r * y_ripple  (r in [-0.006, -0.001])
        float y_main   = v.string_.read(v.string_.len, v.string_.frac);
        float y_ripple = v.string_.read(v.rippleR, 0.0f);

        // Ripple filter (Gabrielli eq. 3–4)
        float y = y_main + v.rippleR_coeff * y_ripple;

        // Additive excitation injection (Gabrielli §3.2): add pulse to feedback signal
        // before loss/dispersion so the energy circulates in the loop.
        if (v.excitePending) {
            static constexpr double kExcCoeff[7] = {
                -3.50e-2, 4.50e-2, -1.44e-2, 1.74e-3, -9.54e-5, 2.53e-6, -2.69e-8
            };
            double t  = 1.0 - double(v.exciteSamples) / double(v.exciteTotal);
            double pt = 0.0;
            double tp = 1.0;
            for (int k = 0; k < 7; ++k) { pt += kExcCoeff[k] * tp; tp *= t; }
            y += float(pt * double(v.exciteScale));
            v.exciteSamples--;
            if (v.exciteSamples <= 0) v.excitePending = false;
        }

        // One-pole loss filter
        v.lossZ = v.lossB0 * y + v.lossA1 * v.lossZ;
        y = v.lossZ;

        // 4-section allpass dispersion
        double yd = double(y);
        for (int i = 0; i < kMaxDisp; ++i) yd = v.disp[i].tick(yd);
        y = float(yd);

        // Single write per sample
        v.string_.write(y);

        // --- Pickup model (Gabrielli §3.3) --------------------------------
        // Comb tap: delay = Ls * x/L
        // Upper pickup (x/L=0.12): tap at round(0.12 * Ls)
        // Lower pickup (x/L=0.06): tap at round(0.06 * Ls)
        int tapU = std::max(1, int(std::round(Params::kPickupUpper * v.string_.len)));
        int tapL = std::max(1, int(std::round(Params::kPickupLower * v.string_.len)));
        float yU = v.string_.read(tapU, 0.0f);
        float yL = v.string_.read(tapL, 0.0f);

        // Polynomial pickup NL (Gabrielli Table 2):
        // coefficients: [0.0, 1.0, 0.0, -0.1] (Horner form)
        auto pickupNL = [](float x) -> float {
            return x * (1.0f + x * x * (-0.1f));
        };
        yU = pickupNL(yU);
        yL = pickupNL(yL);

        // Tone-switch biquads (bypass per switch state)
        for (int i = 0; i < 4; ++i) {
            if (!v.toneBypass[i]) {
                yU = v.toneBiquad[i].tick(yU);
                yL = v.toneBiquad[i].tick(yL);
            }
        }

        upper_sum = double(yU);
        lower_sum = double(yL);

    } else {
        // ================================================================
        // Stage 1: modal resonators
        // ================================================================

        // pitch glide: amplitude modulation on fundamental
        double glide_mod = 1.0;
        if (v.glideOffset > 1e-9) {
            v.glideOffset *= v.glideRate;
            glide_mod = std::min(1.15, 1.0 + v.glideOffset * 200.0);
        }

        double tone = double(params_.tone);
        static constexpr double kToneW[kNumPartials] = { 0.0, 0.3, 0.6, 0.9, 1.1, 1.3 };

        for (int k = 0; k < kNumPartials; ++k) {
            double yu = v.upRes[k].tick();
            double yl = v.loRes[k].tick();

            yu *= v.pdamp[k];
            yl *= v.pdamp[k];

            if (k == 0) { yu *= glide_mod; yl *= glide_mod; }

            // cross-partial beating (2.5% AM)
            double beat_depth = 0.025;
            double beat_mod = 1.0 + beat_depth * std::sin(v.beatPhase[k]);
            if (k > 0) beat_mod = 1.0 - beat_depth * std::sin(v.beatPhase[k-1]);
            v.beatPhase[k] += v.beatRate[k];
            if (v.beatPhase[k] > 2.0 * kPi) v.beatPhase[k] -= 2.0 * kPi;
            yu *= beat_mod;
            yl *= beat_mod;

            // brightness sag (only while held)
            if (!v.releasing) {
                yu *= v.sagEnv[k];
                yl *= v.sagEnv[k];
                v.sagEnv[k] = v.sagRate * v.sagEnv[k] + (1.0 - v.sagRate);
            }

            double tw = std::max(0.1, 1.0 + tone * kToneW[k]);
            upper_sum += yu * params_.partialWUpper[k] * tw;
            lower_sum += yl * params_.partialWLower[k] * tw;
        }
    }

    // --- key-off damper (fast felt clamp) --------------------------------
    if (v.releasing) {
        v.damp_env += (1.0 - v.damp_env) * v.damp_rate;
        for (int k = 0; k < kNumPartials; ++k) {
            double rate = v.damp_rate / params_.pdampMult[k];
            v.pdamp[k] *= (1.0 - rate);
            if (v.pdamp[k] < 0.0) v.pdamp[k] = 0.0;
        }
        // Also reduce DWG loop via loss increase (implicit — pdamp multiplies output)
    }

    // --- damper-thud noise on release ------------------------------------
    double damper_n = 0.0;
    if (v.releasing) {
        float noise = xrand(rng_);
        v.damp_lp += 0.08 * (double(noise) - v.damp_lp);
        double thump = std::exp(-v.damp_env * 10.0)
                     * (v.damp_env < 0.3 ? v.damp_env / 0.3 : 1.0);
        damper_n = v.damp_lp * double(params_.damperNoise) * thump * 0.1;
    }

    // --- pickup blend and stereo spread ----------------------------------
    double pmix    = double(params_.pickupMix);
    double w_upper = std::max(1e-6, 1.0 - pmix);
    double w_lower = std::max(1e-6, pmix);
    double w_norm  = w_upper + w_lower;
    w_upper /= w_norm;
    w_lower /= w_norm;

    double sig  = upper_sum * w_upper + lower_sum * w_lower;
    double side = (upper_sum * w_upper - lower_sum * w_lower)
                * double(params_.stereoSpread) * 0.3;
    sig += double(strike_noise) + damper_n;

    // register gain (treble is brighter)
    double key_pos = std::log(v.freq / 32.7) / std::log(1046.5 / 32.7);
    key_pos = std::max(0.0, std::min(1.0, key_pos));
    double reg_gain = 0.5 + 0.5 * key_pos;

    outL += float((sig + side) * reg_gain);
    outR += float((sig - side) * reg_gain);

    // --- voice retirement -------------------------------------------------
    if (v.releasing) {
        // Use pdamp-weighted energy: when the damper has zeroed the output the voice retires promptly
        // rather than waiting for the resonator's natural decay.
        double energy = 0.0;
        for (int k = 0; k < kNumPartials; ++k)
            energy += v.pdamp[k] * (std::fabs(v.upRes[k].a) + std::fabs(v.loRes[k].a));
        if (v.dwgActive)
            energy += std::fabs(double(v.string_.buf[v.string_.writePos & kDelayMask]));
        if (energy < 1e-5) v.active = false;
    }
}

// ============================================================================
// Engine lifecycle
// ============================================================================

Engine::Engine()
    : voices_(new ClavVoice[kNumKeys])
{
}

Engine::Engine(const Params& params)
    : voices_(new ClavVoice[kNumKeys]), params_(params)
{
}

Engine::~Engine() = default;

void Engine::setParams(const Params& params)
{
    params_ = params;
}

void Engine::setSampleRate(double fs)
{
    fs_ = fs;
    prepare();
}

void Engine::prepare()
{
    allSoundOff();
    hfLpL_ = hfLpR_ = mechLp_ = 0.0;
}

int Engine::maxVoices() const
{
    if (params_.maxVoices <= 0.0f) return kNumKeys;
    return int(params_.maxVoices);
}

// ============================================================================
// Polyphony management
// ============================================================================

void Engine::activate(int keyIdx)
{
    if (listed_[keyIdx]) return;
    if (activeCount_ >= int(std::size(active_))) return;
    active_[activeCount_++] = keyIdx;
    listed_[keyIdx] = true;
}

void Engine::makeRoom(int keyIdx)
{
    const int limit = maxVoices();
    if (limit <= 0 || activeCount_ < limit) return;

    // steal quietest active voice (excluding the one about to start)
    int   stealIdx = -1;
    double stealE  = 1e30;
    for (int i = 0; i < activeCount_; ++i) {
        const int k = active_[i];
        if (k == keyIdx) continue;
        double energy = 0.0;
        for (int p = 0; p < kNumPartials; ++p)
            energy += std::fabs(voices_[k].upRes[p].a);
        if (energy < stealE) { stealE = energy; stealIdx = i; }
    }
    if (stealIdx < 0) return;
    const int k = active_[stealIdx];
    voices_[k].active = false;
    listed_[k] = false;
    active_[stealIdx] = active_[--activeCount_];
}

// ============================================================================
// MIDI interface
// ============================================================================

void Engine::noteOn(int note, int velocity)
{
    if (!inRange(note)) return;
    const int k = keyIndex(note);
    keyDown_[k] = true;
    makeRoom(k);
    initVoice(voices_[k], note, float(velocity));
    activate(k);
}

void Engine::noteOff(int note)
{
    if (!inRange(note)) return;
    const int k = keyIndex(note);
    keyDown_[k] = false;

    ClavVoice& v = voices_[k];
    if (!v.active || v.releasing) return;

    v.releasing = true;
    // damp_rate = 1 / (damperRelease * sr)
    double rel_time = double(params_.damperRelease);
    if (rel_time < 0.01) rel_time = 0.01;
    v.damp_rate = 1.0 / (rel_time * fs_);
}

void Engine::processMidiController(int /*cc*/, int /*value*/) {}  // no sustain pedal on D6

void Engine::allNotesOff()
{
    for (int i = 0; i < kNumKeys; ++i)
        if (voices_[i].active && !voices_[i].releasing)
            noteOff(i + kFirstKey);
}

void Engine::allSoundOff()
{
    for (int i = 0; i < kNumKeys; ++i) {
        voices_[i].active    = false;
        voices_[i].releasing = false;
        listed_[i]           = false;
        keyDown_[i]          = false;
    }
    activeCount_ = 0;
}

// ============================================================================
// Process
// ============================================================================

void Engine::process(float* outL, float* outR, int nFrames)
{
    std::memset(outL, 0, size_t(nFrames) * sizeof(float));
    std::memset(outR, 0, size_t(nFrames) * sizeof(float));

    for (int i = 0; i < nFrames; ++i) {
        float sumL = 0.0f, sumR = 0.0f;

        int vi = 0;
        while (vi < activeCount_) {
            const int k = active_[vi];
            ClavVoice& v = voices_[k];
            renderVoice(v, sumL, sumR);
            if (!v.active) {
                listed_[k] = false;
                active_[vi] = active_[--activeCount_];
            } else {
                ++vi;
            }
        }

        // --- drive: tanh saturation for keyboard grit --------------------
        double ml = double(sumL), mr = double(sumR);
        const double drive = double(params_.drive);
        if (drive > 0.01) {
            const double pre  = 1.0 + drive * 5.0;
            const double post = 1.0 / (1.0 + drive * 3.5);
            ml = std::tanh(ml * pre) * post;
            mr = std::tanh(mr * pre) * post;
        }

        // --- HF roll-off: Clavinet pickup + amp cap ~8 kHz ---------------
        {
            double tone = double(params_.tone);
            double fc   = std::max(4000.0, std::min(12000.0, 8000.0 + tone * 2500.0));
            double a_hf = std::exp(-2.0 * kPi * fc / fs_);
            hfLpL_ = a_hf * hfLpL_ + (1.0 - a_hf) * ml;
            hfLpR_ = a_hf * hfLpR_ + (1.0 - a_hf) * mr;
            ml = hfLpL_;
            mr = hfLpR_;
        }

        // --- mechanical noise floor ~-74 dBFS, 200 Hz LP -----------------
        {
            double mn    = double(xrand(rng_)) * 0.00010;
            double coeff = 1.0 - std::exp(-2.0 * kPi * 200.0 / fs_);
            mechLp_ += coeff * (mn - mechLp_);
            ml += mechLp_ * 0.5;
            mr += mechLp_ * 0.5;
        }

        outL[i] = float(ml);
        outR[i] = float(mr);
    }
}

} // namespace pmp
