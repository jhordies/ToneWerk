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
// Key index = MIDI note - kFirstKey (F1=0 ... E6=59)
// ----------------------------------------------------------------------------

void Params::fillB()
{
    // Anchor points from the paper (midi note, B value).
    // The wound/unwound boundary near D3 causes a step; paper gives two entries
    // at D3 (MIDI 62): wound=5.73e-5 and unwound=3.82e-5. We model this as a
    // discontinuity at key index 21 (D3 = MIDI 62, index = 62-41 = 21).
    struct Anchor { int idx; double b; };
    static constexpr Anchor kAnchors[] = {
        {  0, 5.57e-5 },  // F1  (MIDI 41) — wound
        {  4, 4.42e-5 },  // A1  (MIDI 45) — wound
        { 21, 5.73e-5 },  // D3  (MIDI 62) — wound  (last wound string)
        { 22, 3.82e-5 },  // D3  (MIDI 62+1 = 63) — unwound (first unwound)
        { 48, 1.26e-4 },  // F5  (MIDI 89)
        { 59, 2.17e-4 },  // E6  (MIDI 100)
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
    { "funky",              "Funky",          0.15f, 0.70f, 0.35f, 0.55f, 0.15f, 0.06f, 0.40f },
    { "stevie_wonder",      "Stevie Wonder",  0.50f, 0.55f, 0.45f, 0.60f, 0.12f, 0.07f, 0.30f },
    { "muted",              "Muted",          0.50f, 0.00f, 0.05f, 0.20f, 0.20f, 0.10f, 0.25f },
    { "treble",             "Treble",         0.10f, 0.90f, 0.20f, 0.60f, 0.08f, 0.06f, 0.45f },
    { "wah_lead",           "Wah Lead",       0.20f, 0.80f, 0.50f, 0.65f, 0.10f, 0.05f, 0.50f },
    { "warm",               "Warm",           0.80f, -0.20f, 0.08f, 0.30f, 0.12f, 0.09f, 0.30f },
    { "soft_jazz",          "Soft Jazz",      0.60f, 0.10f, 0.05f, 0.25f, 0.08f, 0.12f, 0.20f },
    { "clavinet_clean",     "Clavinet Clean", 0.50f, 0.20f, 0.00f, 0.35f, 0.05f, 0.08f, 0.35f },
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
