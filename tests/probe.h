// probe.h - small helpers shared by the Subz tests. SPDX-License-Identifier: MIT
#pragma once
#include "sub_engine.h"
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
using namespace sub;
using Source = std::function<void(double, float&, float&)>;
constexpr double kPi = 3.14159265358979323846;
inline Settings program(int k) { Settings s; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, s.v); return s; }
inline Settings with(Settings s, int p, float v) { s.v[p] = v; return s; }
inline Settings only()                 // the bare sub, alone and at the level of the source: no tail, no drive, no boost
{
    Settings s = program(0);
    s.v[kBoost] = 0; s.v[kSub] = 0; s.v[kDrive] = 0; s.v[kTail] = 40; s.v[kListen] = 1; s.v[kPhase] = 1;
    return s;
}
struct Run
{
    std::unique_ptr<Engine> e{ new Engine }; float fs; double t = 0; std::vector<float> L, R, I;
    explicit Run(float rate = 48000.0f) : fs(rate) { e->prepare(rate); }
    void go(const Settings& s, double sec, const Source& src, int block = 128)
    {
        std::vector<float> a((size_t)block), b((size_t)block), c((size_t)block), d((size_t)block);
        for (int left = (int)(sec * fs); left > 0; left -= block)
        {
            const int n = std::min(left, block);
            for (int i = 0; i < n; ++i) { src(t, a[(size_t)i], b[(size_t)i]); t += 1.0 / fs; }
            e->process(s, a.data(), b.data(), c.data(), d.data(), n);
            I.insert(I.end(), a.begin(), a.begin() + n); L.insert(L.end(), c.begin(), c.begin() + n); R.insert(R.end(), d.begin(), d.begin() + n);
        }
    }
    double rms(const std::vector<float>& x, double from, double to) const
    { double q = 0; const size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size()); for (size_t i = a; i < b; ++i) q += (double)x[i] * x[i]; return std::sqrt(q / (double)(b - a)); }
    double peak(double from = 0, double to = 1e9) const { double p = 0; for (size_t i = (size_t)(from * fs); i < L.size() && i < (size_t)(to * fs); ++i) p = std::max(p, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); return p; }
};
// size of one frequency in a stretch of sound (Hann window)
inline double tone(const std::vector<float>& x, double fs, double hz, double from, double to)
{
    std::complex<double> z = 0; double w = 0; const size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size());
    for (size_t i = a; i < b; ++i) { const double h = 0.5 - 0.5 * std::cos(2 * kPi * (double)(i - a) / (double)(b - a)); z += h * (double)x[i] * std::polar(1.0, -2 * kPi * hz * (double)i / fs); w += h; }
    return 2 * std::abs(z) / w;
}
// the frequency near `hz`: from how its phase turns between two halves of the stretch
inline double pitch(const std::vector<float>& x, double fs, double hz, double from, double to)
{
    auto ph = [&](double a, double b) { std::complex<double> z = 0; const size_t n0 = (size_t)(a * fs), n1 = (size_t)(b * fs); for (size_t i = n0; i < n1 && i < x.size(); ++i) z += (0.5 - 0.5 * std::cos(2 * kPi * (double)(i - n0) / (double)(n1 - n0))) * (double)x[i] * std::polar(1.0, -2 * kPi * hz * (double)i / fs); return std::arg(z); };
    const double half = 0.5 * (to - from), q = half * 0.5; double d = ph(from + q, to) - ph(from, to - q); d -= 2 * kPi * std::round(d / (2 * kPi));
    return hz + d / (2 * kPi * q);
}
inline Source sine2(double hz, double amp) { return [=](double t, float& l, float& r) { l = r = (float)(amp * std::sin(2 * kPi * hz * t)); }; }
inline double toDb(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }
inline double cents(double a, double b) { return 1200 * std::log2(a / b); }
// a drum machine kick: `lo` Hz with a fast drop from lo + `drop`, dead after about 6 x `dec`
inline double kick(double t, double lo = 50, double drop = 110, double dec = 0.09) { return t < 0 ? 0 : std::exp(-t / dec) * std::sin(2 * kPi * (lo * t + drop * 0.028 * (1 - std::exp(-t / 0.028)))); }
// a long 808: pitch settles from +6 Hz, ring of about a second
inline double boom(double t, double lo = 49, double dec = 0.42) { return t < 0 ? 0 : std::exp(-t / dec) * std::sin(2 * kPi * (lo * t + 60 * 0.012 * (1 - std::exp(-t / 0.012)) + 6 * 0.15 * (1 - std::exp(-t / 0.15)))); }
// a plain loop at a sensible track level: kick, snare, hat, bass line, chord
inline void loop(double t, float& l, float& r)
{
    static Rng n(3); const double b = std::fmod(t, 0.5), h = std::fmod(t, 0.125), s = std::fmod(t + 0.5, 1.0);
    const double k = kick(b), sn = std::exp(-s * 22) * (0.6 * n.next() + 0.4 * std::sin(6.2832 * 190 * s)), hat = std::exp(-h * 70) * n.next();
    const double ch = std::sin(6.2832 * 220 * t) + std::sin(6.2832 * 277.2 * t) + std::sin(6.2832 * 329.6 * t);
    l = (float)(0.42 * k + 0.28 * sn + 0.07 * hat + 0.05 * ch); r = (float)(0.42 * k + 0.26 * sn + 0.08 * hat + 0.05 * ch);
}
