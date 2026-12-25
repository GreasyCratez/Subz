// sub_params.h - Subz: the parameter list, every knob's range and text, and the programs.
//
// SPDX-License-Identifier: MIT
//
// The order is permanent once the plugin is released: append, never insert.
//   0       Output     level after everything (the MPC nudges parameter 0 on every load: harmless)
//   1..5    the face of the 1970s unit and its later two-band form: Operate, Low Boost, Sub, one level per band
//   6..15   ours, for beat makers
//   16..23  BENT       eight circuit bends
//   24..    read-only display values (note, lamps, the picture); nothing in the sound reads them
#ifndef SUB_PARAMS_H
#define SUB_PARAMS_H

#include <cmath>
#include <cstdio>
#include <string>

namespace sub {

enum : int
{
    kOutput = 0, kOperate, kBoost, kSub, kLow, kHigh, kTail, kMode, kTune, kDrive, kPhase, kTight, kMono, kListen, kThresh, kMix,
    kSkip, kLeak, kDroop, kMains, kRattle, kWobble, kChip, kBend,
    kNumUser,                                   // 24
    kNote = kNumUser, kHz, kLedLow, kLedHigh, kLamp,
    kColIn0,                                    // 38 columns: what came in
    kColSub0 = kColIn0 + 38,                    // 38 columns: the new sub
    kNumParams = kColSub0 + 38
};
constexpr int kColumns = 38, kColRows = 12;     // the picture: columns, and rows of each half
constexpr int kLeds = 3;                        // per band
constexpr int kNoteLo = 12, kNoteCount = 25;    // Tune: C0 (16.35 Hz) .. C2 (65.4 Hz), C4 = middle C

enum class Fmt { Db, SubDb, Tail, Note, Off, Pct, Hz };
struct Control { const char* id; const char* name; float lo, hi, def; float skew; int steps; Fmt fmt; };
constexpr Control kCtl[] = {
    { "output", "Output", -24, 12, 0, 1, 73, Fmt::Db },
    { "boost", "Low Boost", 0, 12, 1.5f, 1, 121, Fmt::Db },
    { "sub", "Sub", -30, 6, -8, 1, 73, Fmt::SubDb },
    { "low", "24-36 Hz", 0, 100, 100, 1, 101, Fmt::Off },
    { "high", "36-56 Hz", 0, 100, 100, 1, 101, Fmt::Off },
    { "tail", "Tail", 40, 4000, 250, 0.35f, 101, Fmt::Tail },
    { "tune", "Tune", (float)kNoteLo, (float)(kNoteLo + kNoteCount - 1), 29, 1, kNoteCount, Fmt::Note },
    { "drive", "Drive", 0, 100, 15, 1, 101, Fmt::Off },
    { "tight", "Tight", 19, 120, 19, 0.6f, 102, Fmt::Hz },
    { "mono", "Mono Lows", 39, 250, 39, 0.6f, 102, Fmt::Hz },
    { "thresh", "Threshold", -50, -10, -40, 1, 81, Fmt::Db },
    { "mix", "Mix", 0, 100, 100, 1, 101, Fmt::Pct },
    { "b_skip", "Skip", 0, 100, 0, 1, 101, Fmt::Off },
    { "b_leak", "Leak", 0, 100, 0, 1, 101, Fmt::Off },
    { "b_droop", "Droop", 0, 100, 0, 1, 101, Fmt::Off },
    { "b_mains", "Mains", 0, 100, 0, 1, 101, Fmt::Off },
    { "b_rattle", "Rattle", 0, 100, 0, 1, 101, Fmt::Off },
    { "b_wobble", "Wobble", 0, 100, 0, 1, 101, Fmt::Off },
};
inline int controlOf(int p)                     // row of kCtl, -1 for a switch or a list
{
    switch (p)
    {
        case kOutput: return 0;
        case kBoost: return 1;
        case kSub: return 2;
        case kLow: return 3;
        case kHigh: return 4;
        case kTail: return 5;
        case kTune: return 6;
        case kDrive: return 7;
        case kTight: return 8;
        case kMono: return 9;
        case kThresh: return 10;
        case kMix: return 11;
        default: return p >= kSkip && p <= kWobble ? p - kSkip + 12 : -1;
    }
}
inline float valueAt(const Control& c, int step)
{
    const float t = (float)step / (float)(c.steps - 1);
    return c.lo + (c.hi - c.lo) * (c.skew == 1.0f ? t : std::pow(t, 1.0f / c.skew));
}
inline int stepOf(const Control& c, float v)
{
    float t = (v - c.lo) / (c.hi - c.lo);
    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
    if (c.skew != 1.0f) t = std::pow(t, c.skew);
    return (int)std::lround(t * (float)(c.steps - 1));
}
inline const char* noteName(int midi, char (&b)[8])
{
    static const char* const n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    std::snprintf(b, sizeof b, "%s%d", n[((midi % 12) + 12) % 12], midi / 12 - 1);
    return b;
}
inline float noteHz(float midi) { return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f); }
inline bool isOff(const Control& c, float v)    // the lowest step of these reads Off and is off
{
    if (c.fmt == Fmt::SubDb || c.fmt == Fmt::Tail || c.fmt == Fmt::Hz) return stepOf(c, v) == 0;
    return c.fmt == Fmt::Off && v < 0.5f;
}
inline std::string textOf(const Control& c, float v)
{
    char b[32], n[8];
    if (isOff(c, v)) return "Off";
    switch (c.fmt)
    {
        case Fmt::Db: case Fmt::SubDb: if (std::fabs(v) < 0.05f) return "0.0 dB"; std::snprintf(b, sizeof b, "%+.1f dB", (double)v); return b;
        case Fmt::Tail:
            if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", (double)v);
            else std::snprintf(b, sizeof b, "%.2f s", (double)v * 0.001);
            return b;
        case Fmt::Note: return noteName((int)std::lround(v), n);
        case Fmt::Hz: std::snprintf(b, sizeof b, "%.0f Hz", (double)v); return b;
        case Fmt::Off: case Fmt::Pct: std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
    }
    return "";
}

// ---- what the display parameters mean -----------------------------------------------------------------------------
constexpr int kNoteSteps = 49;                  // Note: 0 = none, 1..48 = MIDI 11..58 as text
constexpr int kNoteBase = 10;
constexpr float kHzHi = 128.0f;                 // Hz: 0 = none, in tenths
constexpr float kPicLo = -42.0f, kPicHi = 0.0f; // the picture's loudness scale, dBFS peak

struct Prog { const char* name; float v[kNumUser]; };
#define SUB_NO_BENDS 0, 0, 0, 0, 0, 0, 0, 0
// Mode: 0 Follow, 1 Note.   Phase: 0 Auto, 1 Plus, 2 Minus.   Tune in MIDI notes: 28 E1 (41 Hz), 29 F1, 31 G1, 33 A1.
// Tail 40 = Off, Tight 19 = Off, Mono 39 = Off, Sub -30 = Off.
constexpr Prog kProgs[] = {
    //                        Out   Op Boost Sub  Low  High Tail  Mode Tune Drive Phase Tight Mono Listen Thr  Mix
    { "Init",               { 0,    1, 1.5f, -8,  100, 100, 250,  0,   29,  15,   0,    19,   39,  0,     -40, 100, SUB_NO_BENDS } },
    { "Boom Bap Floor",     { 0,    1, 3,    -7,  60,  100, 180,  0,   29,  30,   0,    19,   100, 0,     -36, 100, SUB_NO_BENDS } },
    { "Trap Eighths",       { 0,    1, 0,    -6,  100, 100, 700,  1,   29,  35,   0,    45,   120, 0,     -30, 100, SUB_NO_BENDS } },
    { "808 Extender",       { 0,    1, 0,    -6,  100, 80,  1500, 0,   29,  25,   0,    30,   150, 0,     -46, 100, SUB_NO_BENDS } },
    { "Disco System",       { 0,    1, 4,    -8,  80,  100, 40,   0,   29,  0,    0,    19,   39,  0,     -44, 100, SUB_NO_BENDS } },
    { "House Kick Weight",  { 0,    1, 2,    -7,  40,  100, 220,  1,   31,  10,   0,    35,   120, 0,     -28, 100, SUB_NO_BENDS } },
    { "Techno Rumble",      { 0,    1, 1,    -9,  100, 60,  900,  0,   29,  60,   0,    30,   180, 0,     -34, 100, SUB_NO_BENDS } },
    { "Dub Plate",          { 0,    1, 2,    -7,  100, 100, 400,  0,   28,  5,    0,    19,   200, 0,     -46, 100, SUB_NO_BENDS } },
    { "Small Speakers",     { 0,    1, 2,    -9,  50,  100, 200,  0,   29,  85,   0,    40,   39,  0,     -38, 100, SUB_NO_BENDS } },
    { "Kick Tuner G",       { 0,    1, 0,    -5,  100, 100, 450,  1,   31,  20,   0,    55,   100, 0,     -30, 100, SUB_NO_BENDS } },
    { "Drum Break Belly",   { 0,    1, 2.5f, -8,  30,  100, 120,  0,   29,  40,   0,    28,   110, 0,     -30, 100, SUB_NO_BENDS } },
    { "Bass Guitar Weight", { 0,    1, 0,    -10, 70,  100, 40,   0,   29,  20,   0,    30,   39,  0,     -48, 100, SUB_NO_BENDS } },
    { "Synth Bass Under",   { 0,    1, 0,    -7,  100, 100, 90,   0,   29,  45,   0,    38,   140, 0,     -44, 100, SUB_NO_BENDS } },
    { "Lo-Fi Thump",        { 0,    1, 5,    -11, 20,  100, 150,  0,   29,  70,   0,    45,   250, 0,     -34, 85,  SUB_NO_BENDS } },
    { "Film Hit",           { 0,    1, 1,    -5,  100, 40,  4000, 1,   21,  25,   0,    19,   150, 0,     -24, 100, SUB_NO_BENDS } },
    { "Tight And Deep",     { 0,    1, 0,    -6,  100, 100, 100,  0,   29,  10,   0,    60,   120, 0,     -36, 100, SUB_NO_BENDS } },
    { "Mono Club",          { 0,    1, 2,    -9,  80,  100, 300,  0,   29,  15,   0,    25,   250, 0,     -40, 100, SUB_NO_BENDS } },
    { "Soul Mix Warmth",    { 0,    1, 2.5f, -14, 50,  100, 60,   0,   29,  30,   0,    19,   39,  0,     -46, 70,  SUB_NO_BENDS } },
    //                                                                                                                Skip Leak Droop Mains Rattle Wobble Chip Bend
    { "Bent: Loose Clock",  { 0,    1, 1,    -7,  100, 100, 500,  0,   29,  30,   0,    30,   39,  0,     -40, 100,   60,  15,  0,    0,    0,     0,     0,   1 } },
    { "Bent: Dying Supply", { 0,    1, 0,    -6,  100, 100, 1800, 1,   33,  20,   0,    40,   100, 0,     -34, 100,   0,   0,   75,   20,   0,     0,     0,   1 } },
    { "Bent: Fifths",       { 0,    1, 0,    -7,  100, 100, 600,  1,   36,  25,   0,    45,   100, 0,     -34, 100,   0,   10,  0,    0,    0,     25,    2,   1 } },
    { "Bent: Blown Cone",   { 0,    1, 1,    -7,  100, 100, 350,  0,   29,  50,   0,    30,   39,  0,     -38, 100,   0,   30,  0,    0,    75,    0,     1,   1 } },
};
#undef SUB_NO_BENDS
constexpr int kNumProgs = (int)(sizeof kProgs / sizeof kProgs[0]);

}  // namespace sub
#endif
