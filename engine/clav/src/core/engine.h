// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// engine.h - Clavinet D6 physical model engine
//
// Stage 1 (modal): 6-partial modal resonators per voice, dual-pickup model,
//   rubber-tip thwack, fast key-off damper.  Ported from the calibrated
//   rhodes-tines prototype (instruments/clavinet.c, 23 calibration iterations).
//
// Stage 2 (DWG): delay line replaces modal resonators; adds ripple filter,
//   allpass dispersion, polynomial excitation pulse, comb+NL pickup,
//   4 tone-switch biquads, 3-semitone release pitch drop (Gabrielli 2013).
//
// Runs at 44.1 kHz (calibration rate); InstrumentVoice resamples to host rate.
// No allocations, frees or locks on the audio thread.
// Compile with -fno-fast-math: IEEE arithmetic required.
#pragma once

#include <array>
#include <memory>
#include <string>

#include "config.h"
#include "params.h"

namespace pmp {

class Engine {
public:
    Engine();
    explicit Engine(const Params& params);
    ~Engine();

    // --- setup (not real-time safe) -----------------------------------------------
    void setParams(const Params& params);
    const Params& params() const { return params_; }
    void setSampleRate(double fs);
    void prepare();

    // --- MIDI interface (real-time safe) ------------------------------------------
    void noteOn(int note, int velocity);
    void noteOff(int note);
    void processMidiController(int cc, int value);
    void allNotesOff();
    void allSoundOff();

    void process(float* outL, float* outR, int nFrames);  // stereo, at the prepared rate

    // --- info ---------------------------------------------------------------------
    double sampleRate() const { return fs_; }
    int    activeKeys() const { return activeCount_; }
    int    maxVoices()  const;

    static bool inRange(int note) { return note >= kFirstKey && note <= kLastKey; }
    static int  keyIndex(int note)
    {
        if (note < kFirstKey) return 0;
        if (note > kLastKey)  return kNumKeys - 1;
        return note - kFirstKey;
    }

private:
    struct ClavVoice;
    void initVoice(ClavVoice& v, int note, float velocity);
    void renderVoice(ClavVoice& v, float& outL, float& outR);
    void makeRoom(int keyIdx);
    void activate(int keyIdx);

    Params params_;
    double fs_ = 44100.0;
    uint32_t rng_ = 0xABCDEF01u;

    std::unique_ptr<ClavVoice[]> voices_;
    std::array<bool, kNumKeys>   keyDown_{};
    std::array<bool, kNumKeys>   listed_{};
    std::array<int,  kNumKeys>   active_{};
    int activeCount_ = 0;

    // global output filters (shared across all voices)
    double hfLpL_ = 0, hfLpR_ = 0;    // HF roll-off one-pole state
    double mechLp_ = 0;                // mechanical noise floor LP state
};

} // namespace pmp
