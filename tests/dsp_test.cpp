// dsp_test.cpp - Subz engine tests. SPDX-License-Identifier: MIT
//   dsp_test            everything      dsp_test pitch|hits|phase|clean|note|bent|robust|qlinks|programs   one group
#include "probe.h"
#include <chrono>
#include <string>

static int bad = 0, count = 0;
static void in(const char* what, double got, double lo, double hi)
{ const bool ok = got >= lo && got <= hi; ++count; if (!ok) ++bad; std::printf("%s  %-74s %9.3f  (%g .. %g)\n", ok ? "ok  " : "FAIL", what, got, lo, hi); }
static Source kicks(double amp, double every = 0.5, double lo = 50, double dec = 0.09)
{ return [=](double t, float& l, float& r) { l = r = (float)(amp * kick(std::fmod(t, every), lo, 110, dec)); }; }
static Source boom808(double amp, double lo = 49) { return [=](double t, float& l, float& r) { l = r = (float)(amp * boom(t - 0.02, lo)); }; }
// everything over `hz`, 8th order: where clicks live
static std::vector<float> above(const std::vector<float>& x, float fs, float hz)
{ Svf f[4]; const float q[4] = { 0.5098f, 0.6013f, 0.9f, 2.5629f }; for (int i = 0; i < 4; ++i) f[i].set(hz, fs, q[i]); std::vector<float> y(x); for (float& v : y) for (Svf& s : f) v = s.high(v); return y; }
static double most(const std::vector<float>& x, size_t from = 0) { double p = 0; for (size_t i = from; i < x.size(); ++i) p = std::max(p, (double)std::fabs(x[i])); return p; }

static void pitches()
{
    double worst = 0, dirt = -200, ripple = 0;
    for (double hz = 50; hz <= 110.1; hz += 2.5)
    {
        Run r; r.go(only(), 3, sine2(hz, 0.3)); const double f = hz / 2;
        worst = std::max(worst, std::fabs(cents(pitch(r.L, 48000, f, 1, 3), f)));
        for (double k : { 2.0, 3.0, 4.0, 5.0 }) dirt = std::max(dirt, toDb(tone(r.L, 48000, k * f, 1, 3) / tone(r.L, 48000, f, 1, 3)));
        const double s = toDb(tone(r.L, 48000, f, 1, 3) / 0.3); ripple = std::max(ripple, std::fabs(s + 1.8));
    }
    in("tones 50..110 Hz: the sub against exactly half, worst, cents", worst, 0, 1);
    in("  anything else in it (source, 3/2, 2, 5/2), worst, dB re the sub", dirt, -200, -60);
    in("  its level across the range: at most this far from -1.8 dB re the source", ripple, 0, 1.4);
    for (float fs : { 44100.0f, 96000.0f }) { Run r(fs); r.go(only(), 3, sine2(64, 0.3)); in(fs < 48000 ? "64 Hz at 44.1 kHz, cents" : "64 Hz at 96 kHz, cents", cents(pitch(r.L, fs, 32, 1, 3), 32), -1, 1); }
    { Settings a = with(only(), kHigh, 0), b = with(only(), kLow, 0); auto lev = [](Settings s, double hz) { Run r; r.go(s, 2, sine2(hz, 0.3)); return toDb(r.rms(r.L, 1, 2) * 1.41421 / 0.3); };
      in("only the 24-36 band up: a 55 Hz tone, dB", lev(a, 55), -5, 0); in("  a 100 Hz tone, dB", lev(a, 100), -40, -11);
      in("only the 36-56 band up: a 100 Hz tone, dB", lev(b, 100), -5, 0); in("  a 50 Hz tone, dB", lev(b, 50), -40, -11);
      in("a note right between the bands loses nothing (72 Hz), dB", lev(only(), 72), -2, 0); }
    // two notes at once, one per band: each gets its own octave
    { Run r; r.go(only(), 4, [](double t, float& l, float& q) { l = q = (float)(0.25 * std::sin(2 * kPi * 50 * t) + 0.25 * std::sin(2 * kPi * 98 * t)); });
      in("50 + 98 Hz together: 25 Hz in the sub, dB re one tone", toDb(tone(r.L, 48000, 25, 1, 4) / 0.25), -6, 1); in("  and 49 Hz", toDb(tone(r.L, 48000, 49, 1, 4) / 0.25), -8, 1); }
    { Run r; r.go(only(), 6, [](double t, float& l, float& q) { static double p = 0; if (t == 0) p = 0; const double hz = 110 - 60 * std::min(t / 5, 1.0); p += hz / 48000; l = q = (float)(0.3 * std::sin(2 * kPi * p)); });
      const std::vector<float> h = above(r.L, 48000, 130); in("a slow slide 110 > 50 Hz: anything over 130 Hz, dB re the sub", toDb(most(h, 9600) / 0.3), -120, -40);
      double low = 1; for (double t = 0.2; t < 5.9; t += 0.05) low = std::min(low, r.rms(r.L, t, t + 0.08)); in("  the sub never drops out on the way, lowest 80 ms, dB", toDb(low * 1.41421 / 0.3), -6, 0); }
    // locked, not just in tune: after a slide the sub stands to its source as it does on a steady note (a quarter turn is a count, so twice the angle, to half a turn)
    { double q[2]; for (int k = 0; k < 2; ++k)
      { Run r; double ph = 0; r.go(only(), 4, [&ph, k](double t, float& l, float& x) { ph += (k && t < 2 ? 100 - 25 * t : 50) / 48000; l = x = (float)(0.3 * std::sin(2 * kPi * ph)); });
        auto ang = [&](const std::vector<float>& x, double hz) { std::complex<double> z = 0; for (int i = 144000; i < 144000 + 38400; ++i) z += (double)x[(size_t)i] * std::polar(1.0, -2 * kPi * hz * i / 48000); return std::arg(z); };
        q[k] = 2 * ang(r.L, 25) - ang(r.I, 50); }
      double d = (q[1] - q[0]) / kPi; d -= std::round(d); in("after a slide the sub is still locked to its source, degrees off", std::fabs(d) * 90, 0, 2); }
    // a real bass note: the second harmonic nearly as strong as the first. One sub, an octave under the note, not a second one on the note itself
    { double least = 99; for (double hz : { 41.2, 45.0, 49.0, 55.0 }) for (double p : { 0.0, 1.6, 3.1, 4.7 })
      { Run r; r.go(only(), 3, [=](double t, float& l, float& x) { l = x = (float)(0.20 * std::sin(2 * kPi * hz * t) + 0.16 * std::sin(4 * kPi * hz * t + p) + 0.08 * std::sin(6 * kPi * hz * t + 0.6)); });
        const double q = tone(r.L, 48000, hz / 2, 1, 3); least = std::min(least, toDb(q / 1.41421 / std::sqrt(std::max(1e-12, std::pow(r.rms(r.L, 1, 3), 2) - 0.5 * q * q)))); }
      in("16 bass notes with strong harmonics: the octave below against everything else, worst, dB", least, 12, 200); }
    // the third harmonic can make the wave cross zero three times where it should once: the small extra swings must not be counted
    { double least = 99; for (double p : { 0.0, 0.3, 0.6, 0.9 })
      { Run r; r.go(only(), 2, [=](double t, float& l, float& x) { l = x = (float)(0.10 * std::sin(2 * kPi * 50 * t) + 0.22 * std::sin(6 * kPi * 50 * t + p)); });
        const double q = tone(r.L, 48000, 25, 0.8, 1.8); least = std::min(least, toDb(q / 1.41421 / std::sqrt(std::max(1e-12, std::pow(r.rms(r.L, 0.8, 1.8), 2) - 0.5 * q * q)))); }
      in("wrinkles at the crossings (a loud 3rd harmonic): the octave below against everything else, dB", least, 10, 200); }
    { double least = 99; for (double hz : { 40.0, 42.0 }) for (double p : { 0.0, 1.6, 3.1, 4.7 })
      { Run r; r.go(only(), 2, [=](double t, float& l, float& x) { l = x = (float)(0.10 * std::sin(2 * kPi * hz * t) + 0.10 * std::sin(6 * kPi * hz * t + p)); });
        const double q = tone(r.L, 48000, hz / 2, 0.8, 1.8); least = std::min(least, toDb(q / 1.41421 / std::sqrt(std::max(1e-12, std::pow(r.rms(r.L, 0.8, 1.8), 2) - 0.5 * q * q)))); }
      in("a low E whose 3rd harmonic is as loud: one sub, not a second one on 3/2, dB", least, 10, 200); }
}
static void hits()
{
    { Run r; r.go(only(), 1, [](double t, float& l, float& q) { l = q = (float)(0.8 * kick(t - 0.02)); });
      const double p = r.peak(); double at = 0; for (size_t i = 0; i < r.L.size() && !at; ++i) if (std::fabs(r.L[i]) > 0.5 * p) at = i / 48.0 - 20;
      double first = 0; for (size_t i = 0; i < r.L.size() && !first; ++i) if (std::fabs(r.L[i]) > 0.02 * p) first = i / 48.0 - 20;
      in("kick: the sub starts this long after it, ms", first, 0, 16); in("  half its height is reached after, ms", at, 4, 25);
      in("  its peak, dB re the kick's", toDb(p / 0.8), -9, 0); in("  the pitch it settles on (kick ends on 50 Hz), Hz", pitch(r.L, 48000, 25, 0.12, 0.32), 24.4, 25.9);
      in("  a third of a second on, sub against kick, dB", toDb(r.rms(r.L, 0.32, 0.4) / r.rms(r.I, 0.32, 0.4)), -8, 4);
      in("  clicks: loudest thing over 250 Hz, dB re the sub", toDb(most(above(r.L, 48000, 250)) / p), -120, -38); }
    { Run r; r.go(only(), 2, boom808(0.8)); in("808: clicks, dB re the sub", toDb(most(above(r.L, 48000, 250)) / r.peak()), -120, -40);
      double hi = 0, lo = 99; for (double t = 0.35; t < 1.3; t += 0.05) { const double f = pitch(r.L, 48000, 25, t, t + 0.16); hi = std::max(hi, f); lo = std::min(lo, f); }
      in("  the falling ring: highest pitch of the sub, Hz", hi, 24, 25.8); in("  lowest (an octave jump would read 12)", lo, 24.0, 25.6);
      in("  it dies with the source: 1.2 s on, sub against source, dB", toDb(r.rms(r.L, 1.2, 1.35) / r.rms(r.I, 1.2, 1.35)), -8, 3); }
    { Run r; Settings s = with(only(), kTail, 40); r.go(s, 0.4, sine2(60, 0.5)); r.go(s, 0.6, [](double, float& l, float& q) { l = q = 0; }); in("the source stops dead: 100 ms later the sub is at, dBFS", toDb(r.peak(0.5, 0.6)), -240, -45); }
    for (float ms : { 300.0f, 1000.0f, 3000.0f })
    { Run r; const Settings s = with(only(), kTail, ms); r.go(s, 0.4, sine2(80, 0.5)); r.go(s, 0.001 * ms, [](double, float& l, float& q) { l = q = 0; });
      const double a = 0.45, b = 0.4 + 0.0006 * ms, d = 0.05; const double t60 = 60 * (b - a) / (toDb(r.rms(r.L, a, a + d)) - toDb(r.rms(r.L, b, b + d)));
      char nm[80]; std::snprintf(nm, sizeof nm, "TAIL %.0f ms: time to -60 dB against the dial, ratio", (double)ms); in(nm, t60 / (0.001 * ms), 0.85, 1.15);
      if (ms > 900) in("  it rings on its own note, cents", cents(pitch(r.L, 48000, 40, 0.5, 0.9), 40), -15, 15); }
    { Run r; r.go(with(only(), kTail, 1500), 4, kicks(0.8, 0.25)); in("fast kicks over a long tail: clicks, dB re the sub", toDb(most(above(r.L, 48000, 250)) / r.peak()), -120, -40);
      double lo = 9, hi = 0; for (int k = 4; k < 15; ++k) { const double e = r.rms(r.L, k * 0.25, k * 0.25 + 0.25); lo = std::min(lo, e); hi = std::max(hi, e); } in("  every hit alike, dB between loudest and softest", toDb(hi / lo), 0, 1.5); }
    { double e[2]; for (int k = 0; k < 2; ++k) { Run r; r.go(only(), 1, [k](double t, float& l, float& q) { l = q = (float)((k ? 0.4 : 0.8) * kick(t - 0.02)); }); e[k] = r.rms(r.L, 0, 0.5); } in("a hit half as loud makes a sub half as loud, dB", toDb(e[1] / e[0]), -6.6, -5.4); }
}
static void phases()
{
    // power of the low end (under 90 Hz) with the sub, against dry power + sub power; Auto must never lose to cancelling
    auto low = [](const std::vector<float>& x) { Svf a, b; a.set(90, 48000, 0.54f); b.set(90, 48000, 1.31f); double q = 0; for (size_t i = 0; i < x.size(); ++i) { const double y = b.low(a.low(x[i])); if (i > 96000) q += y * y; } return q; };
    double worst = 99, worstFixed = 99, auto2 = 99;
    for (int mode = 0; mode < 2; ++mode) for (double lo : { 42.0, 46.0, 50.0, 55.0, 62.0 }) for (float tail : { 40.0f, 500.0f }) for (float tune : { 26.0f, 29.0f, 31.0f, 33.0f })
    {
        if (!mode && tune != 26.0f) continue;
        double g[3]; for (int ph = 0; ph < 3; ++ph)
        {
            Settings s = with(with(with(with(program(0), kMode, (float)mode), kTail, tail), kTune, tune), kPhase, (float)ph); s.v[kBoost] = 0; s.v[kSub] = -3; const Source src = kicks(0.35, 0.5, lo);
            Run all, sub1; all.go(s, 8, src); sub1.go(with(s, kListen, 1), 8, src); g[ph] = 10 * std::log10(low(all.L) / (low(all.I) + low(sub1.L)));
        }
        worst = std::min(worst, g[0]); worstFixed = std::min(worstFixed, std::min(g[1], g[2])); auto2 = std::min(auto2, g[0] - std::max(g[1], g[2]));
    }
    in("PHASE Auto, 50 kicks and settings: low end against the power sum, worst, dB", worst, -0.10, 6); in("  the wrong fixed sign would have cost, dB", worstFixed, -12, -0.5); in("  Auto against the better fixed sign, worst, dB", auto2, -0.20, 6);
    { Settings s = with(with(program(0), kBoost, 0), kSub, 0); Run r; r.go(s, 4, kicks(0.35)); in("default kick, sub at full: low end gains, dB", 10 * std::log10(low(r.L) / low(r.I)), 1.5, 6); }
}
static void clean()
{
    Rng q(5); const Settings s = with(program(0), kBoost, 0);
    const Source src[4] = {
        [&q](double t, float& l, float& r) { static float z = 0; const float n = q.next(), h = n - z; z = n; const double e = std::exp(-std::fmod(t, 0.125) * 60); l = (float)(0.4 * e * h); r = (float)(0.3 * e * h); },
        [&q](double t, float& l, float& r) { const double b = std::fmod(t, 0.5); l = r = (float)(std::exp(-b * 18) * (0.35 * q.next() + 0.45 * std::sin(2 * kPi * 185 * b))); },
        [](double t, float& l, float& r) { double y = 0; const double p = 165 * (t - 0.02 * std::cos(2 * kPi * 5 * t) / (2 * kPi * 5)); for (int k = 1; k < 12; ++k) y += std::sin(2 * kPi * k * p) / k; l = r = (float)(0.2 * y * (0.6 + 0.4 * std::sin(2 * kPi * 1.3 * t))); },
        [](double t, float& l, float& r) { l = (float)(0.2 * std::sin(2 * kPi * 220 * t) + 0.2 * std::sin(2 * kPi * 277 * t)); r = (float)(0.2 * std::sin(2 * kPi * 330 * t)); } };
    const char* nm[4] = { "hats", "snare, 185 Hz body and noise", "a voice at 165 Hz with vibrato", "a chord from 220 Hz up" };
    for (int k = 0; k < 4; ++k) { Run r; r.go(s, 3, src[k]); int d = 0; for (size_t i = 0; i < r.L.size(); ++i) d += (r.L[i] != r.I[i]); char b[90]; std::snprintf(b, sizeof b, "%s: samples changed", nm[k]); in(b, d, 0, 0); }
    { Run r; r.go(with(program(3), kOperate, 0), 3, loop); int d = 0; for (size_t i = 0; i < r.L.size(); ++i) d += r.L[i] != r.I[i]; in("OPERATE off: samples changed", d, 0, 0); }
    { Run r; r.go(with(program(3), kMix, 0), 3, loop); int d = 0; for (size_t i = 0; i < r.L.size(); ++i) d += r.L[i] != r.I[i]; in("MIX 0: samples changed", d, 0, 0); }
    { Run r; r.go(program(6), 3, [](double t, float& l, float& x) { l = x = (float)(0.6 * kick(std::fmod(t, 0.5))); }); double d = 0; for (size_t i = 0; i < r.L.size(); ++i) d = std::max(d, (double)std::fabs(r.L[i] - r.R[i])); in("mono in, mono out: largest difference", d, 0, 0); }
    { Run r; r.go(with(program(0), kTail, 400), 1, kicks(0.8)); r.go(program(0), 4, [](double, float& l, float& x) { l = x = 0; }); in("silence after kicks: left over after 3 s, dBFS", toDb(r.peak(4, 5)), -240, -140); }
    // the infrasonic floor: a 38 Hz note and a rumble
    { Run r; r.go(only(), 3, sine2(24, 0.5)); in("a 24 Hz rumble makes no sub, dBFS", toDb(r.peak(0.5)), -240, -80); }
    { Run r; r.go(with(program(3), kListen, 1), 8, kicks(0.8, 0.5, 44)); double lo = 0; for (double f = 2; f < 17; f += 0.5) { const double a = tone(r.L, 48000, f, 1, 8); lo += a * a; } double all = 0; for (double f = 17; f < 80; f += 0.5) { const double a = tone(r.L, 48000, f, 1, 8); all += a * a; }
      in("kicks at 44 Hz with a long tail: energy under 17 Hz, dB re the sub", 10 * std::log10(lo / all), -120, -14); }
    // the ceiling
    { double worst = 0; for (float lev : { 0.5f, 0.8f, 1.0f }) for (int m = 0; m < 2; ++m) { Settings a = with(with(with(program(0), kSub, 6), kBoost, 12), kMode, (float)m); Run r; r.go(a, 4, kicks(lev)); worst = std::max(worst, r.peak() / std::max(0.89, (double)most(r.I))); }
      in("everything up on hot kicks: peak against -1 dBFS or the input's own, ratio", worst, 0.5, 1.0001); }
    { Settings a = with(with(only(), kListen, 0), kSub, -30); a.v[kTight] = 60; Run r; r.go(a, 2, sine2(30, 0.3)); in("TIGHT 60: 30 Hz of the dry sound, dB", toDb(r.rms(r.L, 1, 2) * 1.41421 / 0.3), -14, -10); }
    { Settings a = with(with(only(), kListen, 0), kSub, -30); a.v[kMono] = 150; Run r; r.go(a, 2, [](double t, float& l, float& x) { l = (float)(0.3 * std::sin(2 * kPi * 60 * t)); x = -l; }); in("MONO LOWS 150: 60 Hz in the sides, dB", toDb(r.rms(r.L, 1, 2) * 1.41421 / 0.3), -40, -10); }
    { Settings a = with(with(only(), kListen, 0), kSub, -30); a.v[kBoost] = 9; Run r; r.go(a, 2, sine2(65, 0.1)); in("LOW BOOST +9: 65 Hz, dB", toDb(r.rms(r.L, 1, 2) * 1.41421 / 0.1), 8.8, 9.2); Run x; x.go(a, 2, sine2(1000, 0.1)); in("  1 kHz, dB", toDb(x.rms(x.L, 1, 2) * 1.41421 / 0.1), -0.05, 0.3); }
    { auto lev = [](float th) { Run r; r.go(with(only(), kThresh, th), 2, sine2(60, 0.03)); return toDb(r.peak(1)); }; in("THRESHOLD -40: a -30 dBFS tone makes a sub, dBFS", lev(-40), -34, -28); in("  THRESHOLD -20: it does not", lev(-20), -240, -100); }
}
static void notes()
{
    double worst = 0; for (int n = kNoteLo + 2; n < kNoteLo + kNoteCount; ++n) { Settings s = with(with(with(only(), kMode, 1), kTune, (float)n), kTail, 4000); Run r; r.go(s, 2, [](double t, float& l, float& x) { l = x = (float)(0.7 * kick(t - 0.02)); }); worst = std::max(worst, std::fabs(cents(pitch(r.L, 48000, noteHz((float)n), 0.4, 1.8), noteHz((float)n)))); }
    in("NOTE: 23 notes, each kick rings the chosen one, worst, cents", worst, 0, 1.5);
    Settings s = with(with(with(only(), kMode, 1), kTune, 29), kTail, 2000);
    { Run r; r.go(s, 4, kicks(0.8, 0.375)); in("NOTE, hits on a ringing note: clicks over 250 Hz, dB re the sub", toDb(most(above(r.L, 48000, 250)) / r.peak()), -120, -30); }
    { Run r; r.go(s, 1, [](double t, float& l, float& x) { l = x = (float)(0.8 * kick(t - 0.02)); }); double first = 0; const double p = r.peak(); for (size_t i = 0; i < r.L.size() && !first; ++i) if (std::fabs(r.L[i]) > 0.5 * p) first = i / 48.0 - 20; in("NOTE: half height after, ms", first, 3, 25); in("  peak, dB re the kick", toDb(p / 0.8), -8, 1); }
    { Run r; r.go(s, 0.5, kicks(0.7, 0.5)); r.go(with(s, kMode, 0), 0.5, kicks(0.7, 0.5)); r.go(s, 0.5, kicks(0.7, 0.5)); in("switching Mode while it rings: clicks, dB re the sub", toDb(most(above(r.L, 48000, 400)) / r.peak()), -120, -30); }
    char b[8]; in("Tune's names: MIDI 29 is F1", std::string(noteName(29, b)) == "F1" ? 1 : 0, 1, 1); in("  F1 in Hz", noteHz(29), 43.64, 43.67);
}
static void bent()
{
    Rng q(77); const Source src = [&q](double t, float& l, float& r) { loop(t, l, r); l += 0.02f * q.next(); };
    double diff = 0;
    for (int k = 0; k < kNumProgs; ++k)
    {
        Settings a = program(k); a.v[kBend] = 0; Settings b = a; for (int i = kSkip; i < kChip; ++i) { a.v[i] = 0; b.v[i] = 37.0f + (float)i; } a.v[kChip] = 0; b.v[kChip] = 2;
        Run x, y; x.go(a, 1.5, kicks(0.6)); y.go(b, 1.5, kicks(0.6));
        for (size_t i = 0; i < x.L.size(); ++i) diff += (x.L[i] != y.L[i]) + (x.R[i] != y.R[i]);
    }
    in("BEND off, all programs: samples that differ, whatever the bend knobs say", diff, 0, 0);
    for (int mode = 0; mode < 2; ++mode)
    {
        Settings off = with(with(program(0), kMode, (float)mode), kTail, 600), on = with(off, kBend, 1);
        { Run x, y; x.go(on, 1.5, kicks(0.6)); y.go(off, 1.5, kicks(0.6)); double d = 0; for (size_t i = 0; i < x.L.size(); ++i) d += x.L[i] != y.L[i]; in(mode ? "NOTE: BEND on with every bend at zero, samples that differ" : "FOLLOW: BEND on with every bend at zero, samples that differ", d, 0, 0); }
        for (int i = kSkip; i <= kChip; ++i) for (int hi = 0; hi < 2; ++hi)
        {
            Settings s = with(on, i, i == kChip ? 1.0f + (float)hi : hi ? 100.0f : 40.0f); Run x, y; x.go(s, 3, kicks(0.6)); y.go(off, 3, kicks(0.6));
            double d = 0, e = 0; for (size_t k = 0; k < x.L.size(); ++k) { const double m = x.L[k] - y.L[k]; d += m * m; e += (double)y.L[k] * y.L[k]; }
            char nm[90]; std::snprintf(nm, sizeof nm, "%s, bend %d at %g: difference re the stock sound, dB", mode ? "NOTE" : "FOLLOW", i - kSkip, (double)s.v[i]); in(nm, 10 * std::log10(d / e + 1e-12), -30, 6);
            in("  and its peak", x.peak(), 0.1, 0.9);
        }
        { Settings s = with(with(with(on, kListen, 1), kDrive, 0), kChip, 1); Run r; if (mode) r.go(with(s, kTail, 4000), 2, [](double t, float& l, float& x) { l = x = (float)(0.7 * kick(t - 0.02)); }); else r.go(s, 3, sine2(90, 0.3));
          const double f = mode ? noteHz(29) * 2 / 3 : 30; in("  CHIP Three: a third instead of a half, cents", cents(pitch(r.L, 48000, f, mode ? 0.4 : 1, mode ? 1.8 : 3), f), -3, 3); }
    }
}
static const float kSpan[kNumUser][2] = { { -24, 12 }, { 0, 1 }, { 0, 12 }, { -30, 6 }, { 0, 100 }, { 0, 100 }, { 40, 4000 }, { 0, 1 }, { 12, 36 }, { 0, 100 }, { 0, 2 }, { 19, 120 }, { 39, 250 }, { 0, 1 }, { -50, -10 }, { 0, 100 },
    { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 2 }, { 0, 1 } };
static void robust()
{
    Rng q(5); double worst = -99; int nan = 0;
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        Run r(fs);
        for (int k = 0; k < 2500; ++k)
        {
            Settings s; for (int i = 0; i < kNumUser; ++i) { const float u = q.uni(); s.v[i] = kSpan[i][0] + (kSpan[i][1] - kSpan[i][0]) * (u < 0.1f ? 0 : u > 0.9f ? 1 : u); }
            for (int i : { kOperate, kMode, kPhase, kListen, kChip, kBend, kTune }) s.v[i] = std::floor(s.v[i] + 0.5f);
            s.v[kOutput] = 0; const int kind = k % 7; const float a = kind == 3 ? 40.0f : 1.0f;
            r.L.clear(); r.R.clear(); r.I.clear();
            r.go(s, (32 + (k * 37) % 480) / (double)fs, [&](double t, float& l, float& rr) { l = kind == 0 ? 0.0f : kind == 5 ? NAN : kind == 6 ? INFINITY : kind == 4 ? (float)kick(std::fmod(t, 0.2)) : a * q.next(); rr = kind == 1 ? 1.0f : kind == 4 ? l : a * q.next(); }, 512);
            for (float x : r.L) if (!std::isfinite(x)) ++nan;
            for (float x : r.R) if (!std::isfinite(x)) ++nan;
            if (kind != 3) worst = std::max(worst, toDb(r.peak()));
        }
        Settings s = program(0); r.L.clear(); r.R.clear(); r.go(s, 5, [](double, float& l, float& rr) { l = rr = 0; });
        in("after 2500 random blocks, 5 s of silence is silent, dBFS", toDb(r.rms(r.L, 4, 5)), -240, -120);
        r.L.clear(); r.R.clear(); r.t = 0; r.go(only(), 3, sine2(64, 0.3)); in("... and it works again: 64 Hz gives 32, cents", cents(pitch(r.L, fs, 32, 1, 3), 32), -1, 1);
    }
    in("NaN or infinite samples", nan, 0, 0); in("largest sample at normal input levels, dBFS", worst, -10, 32);
    Run a, b; std::vector<float> n(96000); for (size_t i = 0; i < n.size(); ++i) { float l, r; loop((double)i / 48000, l, r); n[i] = l; } auto src = [&](double t, float& l, float& r) { l = r = n[(size_t)(t * 48000 + 0.5) % n.size()]; };
    for (int p : { 0, 5, kNumProgs - 1 }) { Run c, d; c.go(program(p), 2, src, 1); d.go(program(p), 2, src, 480); double m = 0; for (size_t i = 0; i < c.L.size(); ++i) m = std::max(m, (double)std::fabs(c.L[i] - d.L[i])); in("block size 1 against 480: largest difference", m, 0, 0); }
    // knobs swept fast while a bass holds: nothing over 1 kHz (a steady 60 Hz bass has nothing there)
    for (int i = 0; i < kNumUser; ++i)
    {
        if (i >= kSkip) break;
        Settings s = with(with(program(0), kDrive, 0), kMix, 100); Run r; const Source bass = [](double t, float& l, float& x) { l = (float)(0.3 * std::sin(2 * kPi * 60 * t) + 0.05 * std::sin(2 * kPi * 71 * t)); x = (float)(0.3 * std::sin(2 * kPi * 60 * t)); };
        r.go(s, 0.5, bass); for (int k = 0; k < 120; ++k) { const float u = (float)(0.5 - 0.5 * std::cos(k * 0.35)); float v = kSpan[i][0] + (kSpan[i][1] - kSpan[i][0]) * u; if (kSpan[i][1] - kSpan[i][0] < 3 || i == kTune) v = std::floor(v + 0.5f); r.go(with(s, i, v), 0.01, bass); }
        char nm[80]; std::snprintf(nm, sizeof nm, "sweeping parameter %d: loudest thing over 1 kHz, dBFS", i); in(nm, toDb(most(above(r.L, 48000, 1000), 9600)), -200, i == kDrive ? -30 : i == kBoost ? -40 : -48);
    }
}
static void qlinks()
{
    // every parameter a Q-Link turns: low, middle and high must each sound different from the last, on a kick + bass + chord loop
    for (int i = 0; i < kNumUser; ++i)
    {
        if (i == kBend) continue;                        // its own group above
        Settings s = program(0); s.v[kTail] = 500;
        if (i == kTune) s.v[kMode] = 1;                  // printed on the panel: NOTE MODE
        if (i >= kSkip) s.v[kBend] = 1;
        const int steps = kSpan[i][1] - kSpan[i][0] < 1.5f ? 2 : 3; std::vector<std::vector<float>> o;
        for (int k = 0; k < steps; ++k)
        {
            const float v = kSpan[i][0] + (kSpan[i][1] - kSpan[i][0]) * (float)k / (float)(steps - 1); Run r;
            r.go(with(s, i, v), 3, [](double t, float& l, float& x) { static Rng n(9); if (t == 0) n = Rng(9); const double b = std::fmod(t, 0.5); const double kk = 0.4 * kick(b), hat = 0.05 * n.next() * std::exp(-std::fmod(t, 0.125) * 70); const double w = 0.06 * std::sin(2 * kPi * 82.4 * t); l = (float)(kk + hat + w * (std::fmod(t, 1.0) > 0.5)); x = (float)(kk + 0.5 * hat); });
            o.push_back(r.L);
        }
        double least = 99, first = 0; for (int k = 1; k < steps; ++k) { double d = 0, e = 1e-12; for (size_t j = 0; j < o[0].size(); ++j) { const double m = o[(size_t)k][j] - o[(size_t)k - 1][j]; d += m * m; e += std::max((double)o[(size_t)k][j] * o[(size_t)k][j], (double)o[(size_t)k - 1][j] * o[(size_t)k - 1][j]); } const double step = 10 * std::log10(d / e + 1e-12); if (k == 1) first = step; least = std::min(least, step);
            if (i == kPhase && k == 2) least = step; }           // Auto is by design one of the other two: Plus and Minus must differ, and Auto must be one of them
        if (i == kPhase) { double d = 0; for (size_t j = 0; j < o[0].size(); ++j) d = std::max(d, (double)std::fabs(o[0][j] - o[2][j])); in("PHASE Auto on a steady loop is Plus or Minus, nothing between, dB", std::min(first, toDb(d)), -200, -100); }
        char nm[90]; const int c = controlOf(i); const char* sw = i == kOperate ? "Operate" : i == kMode ? "Mode" : i == kPhase ? "Phase" : i == kListen ? "Listen" : "Chip";
        std::snprintf(nm, sizeof nm, "Q-LINK %-10s low / mid / high: smallest change of sound, dB", c >= 0 ? kCtl[c].name : sw); in(nm, least, -45, 10);
    }
}
#if defined(__SANITIZE_ADDRESS__)
constexpr double kCpuLimit = 100;      // the sanitizers slow the code several times over: only "keeps up" can be asked here
#else
constexpr double kCpuLimit = 4;        // four copies run side by side here; host_sim gives the real number
#endif
static void programs()
{
    double cpu = 0;
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
        for (int k = 0; k < kNumProgs; ++k)
        {
            Run r(fs); const auto t0 = std::chrono::steady_clock::now(); r.go(program(k), 5, loop);
            if (fs == 48000.0f) cpu = std::max(cpu, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 5);
            char nm[96]; std::snprintf(nm, sizeof nm, "%-20s at %.1f kHz: level re dry, dB (peak %.2f)", kProgs[k].name, (double)fs / 1000, r.peak());
            in(nm, toDb(r.rms(r.L, 1, 5) / r.rms(r.I, 1, 5)), -5, 4.5); if (r.peak() > 0.8901) in("  its peak", r.peak(), 0, 0.89);
        }
    in("CPU, worst program, % of one core here (test build)", cpu * 100, 0, kCpuLimit);
}
int main(int argc, char** argv)
{
    const std::string g = argc > 1 ? argv[1] : "";
    if (g.empty() || g == "pitch") pitches();
    if (g.empty() || g == "hits") hits();
    if (g.empty() || g == "phase") phases();
    if (g.empty() || g == "clean") clean();
    if (g.empty() || g == "note") notes();
    if (g.empty() || g == "bent") bent();
    if (g.empty() || g == "robust") robust();
    if (g.empty() || g == "qlinks") qlinks();
    if (g.empty() || g == "programs") programs();
    std::printf("%s: %d checks, %d failed\n", g.empty() ? "all" : g.c_str(), count, bad);
    return bad ? 1 : 0;
}
