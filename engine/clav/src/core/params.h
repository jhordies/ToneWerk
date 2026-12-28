// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// params.h - physical parameters for the Clavinet D6 engine
//
// Per-note tables are indexed by (MIDI note - kFirstKey), 73 entries covering E1–E7 (MIDI 28–100, C4=60).
// Default values are ported from the calibrated rhodes-tines prototype
// (calibration/params/clavinet.json, 23 calibration iterations).
//
// String inharmonicity B: from Gabrielli 2013 Table 1, linearly interpolated.
// T60 curves: prototype calibration (tau_fund_bass, tau_fund_treble, tau_key_track).
// Pickup positions: prototype physical model (upper x/L=0.12, lower x/L=0.06).
#pragma once

#include <string>
#include <cmath>

namespace pmp {

struct Params {
    // --- tuning -----------------------------------------------------------------------
    float a4 = 440.0f;             // [Hz] concert pitch
    float trimDb = 0.0f;           // [dB] output level
    float maxVoices = 0.0f;        // polyphony limit (0 = every key)

    // --- voicing (on top of the calibrated preset) ------------------------------------
    float pickupMix    = 0.5f;     // 0=upper only, 1=lower only
    float tone         = 0.3f;     // -1..+1 tilt
    float drive        = 0.1f;     // 0..1 tanh saturation
    float damperRelease = 0.08f;   // [s] key-off mute time
    float stereoSpread  = 0.35f;   // 0..1
    float hammerNoise   = 0.4f;    // rubber-tip thwack level
    float damperNoise   = 0.1f;    // damper-thud noise level

    // Tone switches (D6 had 4 filter buttons; each is a biquad bypass flag)
    bool toneSoft      = false;
    bool toneMedium    = false;
    bool toneTreble    = false;
    bool toneBrilliant = false;

    // --- calibrated per-partial arrays (kNumPartials = 6 entries) --------------------

    // per-partial T60 scale factor at mid-register (tau_base[k]):
    // T60(k) = tau_fund * tau_base[k] * (1 - tau_key_track * key_pos)
    // calibrated from clavinet.json
    double tauBase[6] = { 1.4817, 1.0449, 0.9182, 0.9178, 0.9023, 0.9723 };

    // T60 of fundamental: bass (key_pos=0) and treble (key_pos=1)
    // Clavinet D6 target: ~1.5s at F2, ~0.25s at E7 (much shorter than Rhodes).
    // Values back-computed from target / (tauBase[0] * tau_ktrack_at_endpoint).
    double tauFundBass    = 1.0124;
    double tauFundTreble  = 0.2438;
    double tauKeyTrack    = 0.3080; // key-position loss scalar

    // per-partial damper speed multipliers (pdamp_mult[k])
    double pdampMult[6] = { 0.9527, 0.7134, 0.0594, 0.0442, 0.0251, 0.0198 };

    // upper pickup partial weights (from calibration loop iter 23)
    double partialWUpper[6] = { 0.9441, 0.4772, 0.0591, 0.0415, 0.0384, 0.0622 };
    // lower pickup partial weights
    double partialWLower[6] = { 1.0008, 0.3867, 0.0631, 0.0441, 0.0480, 0.0542 };

    // --- pickup positions (string length fraction from bridge) ----------------------
    static constexpr double kPickupUpper = 0.12;
    static constexpr double kPickupLower = 0.06;

    // --- inharmonicity B (Gabrielli 2013 Table 1; linearly interpolated) -----------
    // Key positions of the paper's tabulated B values:
    //   E1(28)=8e-4 (extrap.), F2(41)=5e-4, A2(45)=2e-4, D3(62)=9e-5→1e-4 (wound→unwound),
    //   F6(89)=9e-5, E7(100)=8e-5
    // We store one per key (E1–E7), computed by fillB().
    double B[73];

    // --- preset loading -----------------------------------------------------------
    static int presetCount();
    static std::string presetId(int index);
    bool loadPreset(const std::string& id, std::string* error = nullptr);

private:
    void fillB();
    void fillDefaults();
};

} // namespace pmp
