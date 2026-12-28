// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// clav_engine.cpp - SoundEngine adapter for the Clavinet D6 physical model engine
//                   built with pmp renamed to pmp_clav
#include "families.h"

#include <core/engine.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace tw::engines
{
namespace
{
    // The Clavinet DWG model is calibrated at 44.1 kHz (same convention as tines/reeds).
    constexpr double kRate = 44100.0;

    class ClavEngine final : public SoundEngine
    {
    public:
        explicit ClavEngine(const pmp::Params& p) : engine_(p) {}

        double rateFor(double) const override { return kRate; }

        void prepare(double rate) override
        {
            if (rate != engine_.sampleRate())
                engine_.setSampleRate(rate);
        }

        void noteOn(int note, int velocity) override   { engine_.noteOn(note, velocity); }
        void noteOff(int note, int /*relVel*/) override { engine_.noteOff(note); }
        void controller(int cc, int value) override    { engine_.processMidiController(cc, value); }
        void allNotesOff() override                    { engine_.allNotesOff(); }

        // Clavinet engine is stereo — override processStereo directly
        bool isStereo() const override { return true; }

        void process(float* out, int frames) override
        {
            // mono fallback: render stereo into out and a scratch buffer, mix to out
            static thread_local std::vector<float> scratch;
            scratch.assign(size_t(frames), 0.0f);
            engine_.process(out, scratch.data(), frames);
            for (int i = 0; i < frames; ++i)
                out[i] = (out[i] + scratch[i]) * 0.5f;
        }

        void processStereo(float* left, float* right, int frames) override
        {
            engine_.process(left, right, frames);
        }

        int activeKeys() const override  { return engine_.activeKeys(); }
        int lowestKey()  const override  { return pmp::kFirstKey; }
        int highestKey() const override  { return pmp::kLastKey; }

    private:
        pmp::Engine engine_;
    };

} // namespace

std::unique_ptr<SoundEngine> createClavEngine(const Setup& setup, std::string* error)
{
    pmp::Params p;
    if (!p.loadPreset(setup.preset, error))
        return nullptr;

    // All clavXxx voicing params are offsets from the preset (0 = preset as calibrated), matching the convention of
    // all other voicing params. The adapter clamps results to the physical range.
    p.pickupMix    = std::clamp(p.pickupMix   + setup.voicing.clavPickupMix,  0.0f, 1.0f);
    p.tone         = std::clamp(p.tone        + setup.voicing.clavTone,      -1.0f, 1.0f);
    p.drive        = std::clamp(p.drive       + setup.voicing.clavDrive,      0.0f, 1.0f);
    p.toneSoft      = setup.voicing.clavToneSoft      > 0.5f;
    p.toneMedium    = setup.voicing.clavToneMedium    > 0.5f;
    p.toneTreble    = setup.voicing.clavToneTreble    > 0.5f;
    p.toneBrilliant = setup.voicing.clavToneBrilliant > 0.5f;
    p.stereoSpread  = std::clamp(p.stereoSpread + setup.voicing.clavStereoSpread, 0.0f, 1.0f);
    p.damperRelease = std::max(0.01f,
        p.damperRelease * std::pow(2.0f, setup.voicing.damperRelease / 100.0f));
    p.trimDb       += float(setup.trimDb);
    p.maxVoices     = float(std::max(0, setup.maxVoices));

    return std::make_unique<ClavEngine>(p);
}

int clavPresetCount()           { return pmp::Params::presetCount(); }
std::string clavPresetId(int i) { return pmp::Params::presetId(i); }

} // namespace tw::engines
