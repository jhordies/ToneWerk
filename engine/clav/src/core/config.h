// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
// config.h - key range and compile-time constants for the Clavinet D6 engine
#pragma once

namespace pmp {

static constexpr int kFirstKey  = 28;   // E1 (MIDI, C4=60) — matches hybrid Clavinet bank keys.lo
static constexpr int kLastKey   = 100;  // E7 (MIDI, C4=60)
static constexpr int kNumKeys   = kLastKey - kFirstKey + 1;  // 73

static constexpr int kNumPartials = 6;  // modal stage: 6 partials per voice
static constexpr int kMaxDisp     = 4;  // allpass dispersion stages (DWG stage)
static constexpr int kMaxDelay    = 4096;

static constexpr double kPi = 3.14159265358979323846;

} // namespace pmp
