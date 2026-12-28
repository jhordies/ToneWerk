// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// params.cpp - preset table and per-key B interpolation for the Clavinet D6 engine
#include "params.h"
#include "config.h"

#include <algorithm>
#include <cstring>

namespace pmp {

// ----------------------------------------------------------------------------
// Inharmonicity B — Gabrielli 2013 Table 1 anchor points
// Key index = MIDI note - kFirstKey (E1=0 ... E7=72, MIDI 28–100, C4=60)
// ----------------------------------------------------------------------------

void Params::fillB()
{
    // Anchor points from Gabrielli 2013 Table 1 (indices relative to kFirstKey=28).
    // Bass extension E1–E2 (MIDI 28–40) is extrapolated: B increases toward the
    // bass end due to heavier wound strings (8e-4 at E1, interpolated to 5e-4 at F2).
    // The wound/unwound transition near D3 produces a step: the paper lists two
    // entries at D3 — 9e-5 (wound) and 1e-4 (unwound).
    struct Anchor { int idx; double b; };
    static constexpr Anchor kAnchors[] = {
        {  0, 8.0e-4 },  // E1  (MIDI  28) — extrapolated bass
        { 13, 5.0e-4 },  // F2  (MIDI  41) — Table 1: 5E-4
        { 17, 2.0e-4 },  // A2  (MIDI  45) — Table 1: 2E-4
        { 34, 9.0e-5 },  // D3  (MIDI  62) — Table 1: 9E-5 (wound)
        { 35, 1.0e-4 },  // D3+ (MIDI  63) — Table 1: 1E-4 (unwound)
        { 61, 9.0e-5 },  // F6  (MIDI  89) — Table 1: 9E-5
        { 72, 8.0e-5 },  // E7  (MIDI 100) — Table 1: 8E-5
    };
    static constexpr int kN = int(sizeof kAnchors / sizeof kAnchors[0]);

    for (int k = 0; k < kNumKeys; ++k) {
        // Find surrounding anchors and interpolate linearly in log space
        if (k <= kAnchors[0].idx) { B[k] = kAnchors[0].b; continue; }
        if (k >= kAnchors[kN-1].idx) { B[k] = kAnchors[kN-1].b; continue; }

        for (int a = 0; a < kN - 1; ++a) {
            if (k >= kAnchors[a].idx && k <= kAnchors[a+1].idx) {
                double t = double(k - kAnchors[a].idx) /
                           double(kAnchors[a+1].idx - kAnchors[a].idx);
                // log-linear interpolation (B spans ~4× over range)
                B[k] = kAnchors[a].b * std::pow(kAnchors[a+1].b / kAnchors[a].b, t);
                break;
            }
        }
    }
}

void Params::fillDefaults()
{
    fillB();
    // All other fields are member-initialised in params.h
}

// ----------------------------------------------------------------------------
// Presets  (from rhodes-tines bundle/clavinet.lv2/presets/)
// ----------------------------------------------------------------------------

struct PresetDef {
    const char* id;
    const char* name;
    float pickupMix;
    float tone;
    float drive;
    float hammerNoise;
    float damperNoise;
    float damperRelease;
    float stereoSpread;
};

static constexpr PresetDef kPresets[] = {
    // id                   name              pmix  tone  drv   hn    dn    rel   spread
    { "clavinet_model",     "Classic",        0.50f, 0.30f, 0.10f, 0.40f, 0.10f, 0.08f, 0.35f },
};

static constexpr int kNumPresets = int(sizeof kPresets / sizeof kPresets[0]);

int Params::presetCount() { return kNumPresets; }

std::string Params::presetId(int index)
{
    if (index < 0 || index >= kNumPresets) return {};
    return kPresets[index].id;
}

bool Params::loadPreset(const std::string& id, std::string* error)
{
    fillDefaults();

    for (int i = 0; i < kNumPresets; ++i) {
        if (kPresets[i].id == id) {
            const PresetDef& p = kPresets[i];
            pickupMix     = p.pickupMix;
            tone          = p.tone;
            drive         = p.drive;
            hammerNoise   = p.hammerNoise;
            damperNoise   = p.damperNoise;
            damperRelease = p.damperRelease;
            stereoSpread  = p.stereoSpread;
            return true;
        }
    }

    if (error) *error = "Clavinet: unknown preset '" + id + "'";
    return false;
}

} // namespace pmp
