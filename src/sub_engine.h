// sub_engine.h - Subz: puts a new octave under kicks, 808s and basses.
//
// SPDX-License-Identifier: MIT
//
// in L/R --+--> dry: TIGHT (high-pass) > MONO LOWS (takes the lows out of the sides) ------------+--> + --> LOW BOOST --> ceiling --> MIX --> OUTPUT
//          |                                                                                      |
//          +--> mono > 40..112 Hz > split at 72 Hz (4th order, both halves in phase)              |
//                 each band: zero crossings > divide by 2 > steers an oscillator                  |
//                            loudness of the band > loudness of the sub, then TAIL                |
//                 Mode Note: one oscillator on the chosen note, started by every hit              |
//                 x band level > DRIVE > phase sign > x SUB > high-pass 17 Hz --------------------+
//
// The method is that of the 1970s units (US patent 4,182,930, expired): split the lows into bands, find the zero crossings, divide by
// two, and let the band's own loudness carry the new note. One thing is different on purpose. There the divided square flips
// the polarity of the band's audio and a low-pass takes out what is not the octave (3/2 of the source); that low-pass costs about 12 ms at
// 25 Hz. Here the divided wave steers a sine: the same pitch and the same envelope, nothing to filter, nothing to wait for.
//
// Three listeners: the lead hears all the lows at once and is quickest, so it plays kicks, 808s and single basses. The two bands take over only when they
// hold two different notes, or one bass whose 2nd or 3rd harmonic is so loud that the lead could count it instead of the note.
// Phase Auto compares the dry lows with the sub as both will be heard (same filters on both), hit by hit, and keeps the sign that adds.
//
// Pitch: a band counts its own half cycles. The count is the sub's phase (a quarter turn each), so the sub is locked to the source and
// cannot drift; a correction and a new pitch are spread over 3 ms, so nothing ever jumps and nothing has a corner. A crossing after a lobe that was too small is taken back.
// Who may make a sub: loud enough (Threshold, 5 dB of hysteresis), not buried under other sound (the band against everything under 300 Hz), and half cycles between 4 and 14 ms.
// Hats, snares and voices never get there, and with nothing to add the output is the input, bit for bit.
//
// Everything slow is worked out every 16 samples, counted from the start and not from the host's block, so block size does not
// matter. No memory is taken, no lock, no call to the host.
#ifndef SUB_ENGINE_H
#define SUB_ENGINE_H

#include "gc_dyn.h"
#include "sub_params.h"
#include <atomic>
#include <iterator>

namespace sub {
using namespace gcd;

struct Settings { float v[kNumUser] = {}; };

// Written by process(), read by the screen thread. Relaxed atomics, no lock.
struct Screen
{
    static constexpr int kRing = 64;
    std::atomic<float> colIn[kRing], colSub[kRing];      // dBFS peak of a column's time
    std::atomic<uint32_t> count{ 0 };
    std::atomic<float> hz{ 0.0f }, ledLow{ -99.0f }, ledHigh{ -99.0f };
    Screen() { for (int i = 0; i < kRing; ++i) { colIn[i].store(-99.0f); colSub[i].store(-99.0f); } }
};

struct Svf                                               // state variable filter (trapezoidal): safe to sweep
{
    float g = 0, k = 1.41421356f, a1 = 1, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(float hz, float fs, float q)
    {
        g = std::tan(3.14159265f * std::min(hz / fs, 0.45f)); k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick(float x, float& lp, float& bp)
    {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; lp = v2; bp = v1;
    }
    inline float low(float x) { float l, b; tick(x, l, b); return l; }
    inline float high(float x) { float l, b; tick(x, l, b); return x - k * b - l; }
    inline float band(float x) { float l, b; tick(x, l, b); return k * b; }     // 1 at the centre
    void clear() { s1 = s2 = 0; }
};

inline float wrap(float p) { return p - std::floor(p + 0.5f); }                  // turns, to -0.5 .. 0.5
inline float sine(float turns)
{
    float r = wrap(turns);
    if (r > 0.25f) r = 0.5f - r; else if (r < -0.25f) r = -0.5f - r;
    const float x = 6.28318531f * r, q = x * x;
    return x * (1.0f + q * (-1.6666667e-1f + q * (8.3333333e-3f + q * (-1.9841270e-4f + q * 2.7557319e-6f))));
}

struct Osc                                               // one sounding sub
{
    float p = 0, inc = 0, err = 0, rate = 0, a = 0, soft = 0, sign = 1, drift = 0, age = 0, turnRate = 0;
    void clear() { p = err = rate = a = soft = drift = age = turnRate = 0; inc = 0; sign = 1; }
};

// The shape of the sub: DRIVE bends a sine of size one, so the harmonics do not depend on how loud the hit was.
struct Shape
{
    float k = 0, b = 0, f0 = 0, norm = 1, knob = -1;
    static inline float t(float x) { return x / std::sqrt(1.0f + x * x); }
    void set(float drive)
    {
        if (drive == knob) return;
        knob = drive;
        k = 5.0f * drive * drive + 1.2f * drive; b = 0.35f * drive; f0 = t(k * b);
        if (k < 1e-3f) { k = 0; norm = 1; return; }
        float m = 0, q = 0;
        for (int i = 0; i < 32; ++i) { const float y = t(k * (sine((float)i / 32.0f) + b)) - f0; m += y; q += y * y; }
        q = q / 32.0f - (m / 32.0f) * (m / 32.0f);
        norm = 0.70710678f / std::sqrt(std::max(q, 1e-9f));       // the same power as the sine
        f0 += m / 32.0f;
    }
    inline float operator()(float u) const { return k == 0.0f ? u : (t(k * (u + b)) - f0) * norm; }
};

class Engine
{
public:
    Engine() { prepare(48000.0f); }

    void prepare(float rate)
    {
        fs_ = rate > 1000.0f ? rate : 44100.0f;
        lp_[0].set(112, fs_, 0.5411961f); lp_[1].set(112, fs_, 1.3065630f); hp_.set(32, fs_, 0.7071068f);
        for (int i = 0; i < 2; ++i) { splitL_[i].set(72, fs_, 0.7071068f); splitH_[i].set(72, fs_, 0.7071068f); }
        floor_.set(17, fs_, 0.7071068f); dryLow_.set(90, fs_, 0.7071068f); subLow_.set(90, fs_, 0.7071068f); near300_.set(300, fs_, 0.7071068f); rattleF_.set(340, fs_, 3.0f);
        for (Svf& f : boost_) f.set(65, fs_, 0.75f);
        k1_ = coef(0.001f); k15_ = coef(0.0015f); k25_ = coef(0.0025f); k3_ = coef(0.003f); k5_ = coef(0.005f); k8_ = coef(0.008f); kGain_ = coef(0.010f);
        kWide_ = coef(0.080f); kNear_ = coef(0.006f); { const float w = 3.14159265f * 150.0f / fs_; nearG_ = w / (1.0f + w); } kHold_ = coef(0.200f); kRel_ = coef(0.120f); kSlow_ = coef(0.040f); kRat_ = coef(0.012f); kLeak_ = coef(0.00012f);
        minHalf_ = 0.0038f * fs_; steep_ = 980.0f / fs_; maxHalf_ = 0.0140f * fs_; colLen_ = (int)(fs_ / 14.0f);
        reset();
    }

    void reset()
    {
        for (Svf* f : { &lp_[0], &lp_[1], &hp_, &splitL_[0], &splitL_[1], &splitH_[0], &splitH_[1], &floor_, &dryLow_, &subLow_, &near300_, &rattleF_, &boost_[0], &boost_[1], &tight_[0], &tight_[1], &mono_ }) f->clear();
        lead_.clear(60.0f / fs_); band_[0].clear(58.0f / fs_); band_[1].clear(90.0f / fs_); two_ = false; twoFor_ = 0;
        note_.clear(); noteOld_.clear(); fresh_ = true; tick_ = 0; last_ = beforeLast_ = leakSum_ = 0;
        std::fill(std::begin(seen_), std::end(seen_), -1e9f);
        wide_ = slow_ = near_ = heard_ = nearAp_ = nearLate_ = nearSince_ = nearTop_ = nearSlope_ = nearWas_ = low4_ = 0; sinceHit_ = fs_; hold_ = 0; duck_ = 1; pol_ = polGoal_ = 1; corr_ = dd_ = ss_ = 0; memory_ = 0; hits_ = 0;
        skipLeft_ = 0; skipMul_ = 1; wobble_ = 0; rattle_ = 0; square_ = 0; swap_ = false; rng_ = Rng(0x5b2u);
        colN_ = 0; colIn_ = colSub_ = 0; wasBent_ = false;
        screen_.hz.store(0.0f, std::memory_order_relaxed);
        screen_.ledLow.store(-99.0f, std::memory_order_relaxed); screen_.ledHigh.store(-99.0f, std::memory_order_relaxed);
    }

    Screen& screen() { return screen_; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (tick_ == 0) control(s);
            tick_ = (tick_ + 1) & 15;
            const float l = finite(inL[i]), r = finite(inR[i]);
            smooth();

            // ---- the dry side
            float dl = l, dr = r;
            if (tightOn_.y != 0.0f) { dl += tightOn_.y * (tight_[0].high(l) - l); dr += tightOn_.y * (tight_[1].high(r) - r); }
            if (monoOn_.y != 0.0f) { const float side = 0.5f * (dl - dr), lows = monoOn_.y * (side - mono_.high(side)); dl -= lows; dr += lows; }

            // ---- the lows, in two bands that stay in phase with each other
            const float m = 0.5f * (l + r);
            const float all = std::max(std::fabs(l), std::fabs(r));
            wide_ = all > wide_ ? all : wide_ + (all - wide_) * kWide_;
            const float lo300 = near300_.low(m), nv = (lo300 - nearAp_) * nearG_, nl = nv + nearAp_;
            nearAp_ = nl + nv;                               // the same steady envelope for everything under 300 Hz
            const float nq = 2.0f * nl - lo300, ne = std::sqrt(lo300 * lo300 + nq * nq);
            near_ = ne > near_ ? ne : near_ + (ne - near_) * kNear_;
            // and its half cycles: a long one means a kick or a bass, some milliseconds before the bands themselves can tell
            nearSince_ += 1.0f; low4_ -= 1.0f;
            nearLate_ += (near_ - nearLate_) * k25_;
            if (near_ > 4.0f * nearLate_) nearSince_ = 0.0f;         // something new just began: what came before does not count
            if ((lo300 > 0.0f) != (nearWas_ > 0.0f)) { nearSince_ = 0.0f; nearTop_ = 0.0f; nearSlope_ = 0.0f; }
            nearTop_ = std::max(nearTop_, std::fabs(lo300)); nearSlope_ = std::max(nearSlope_, std::fabs(lo300 - nearWas_)); nearWas_ = lo300;
            if (nearSince_ >= 0.87f * minHalf_ && nearSince_ <= maxHalf_ && nearTop_ > 0.6f * near_ && nearSlope_ < steep_ * nearTop_) low4_ = 0.015f * fs_;
            heard_ = lead_.env;
            const float x = hp_.high(lp_[1].low(lp_[0].low(m)));
            const bool start = lead_.tick(*this, x);
            band_[0].tick(*this, splitL_[1].low(splitL_[0].low(x)));
            band_[1].tick(*this, splitH_[1].high(splitH_[0].high(x)));
            const float e = lead_.e;
            sinceHit_ += 1.0f;
            const bool again = e > 1.6f * slow_ + thrOpen_ && sinceHit_ > 0.075f * fs_;       // a new hit on top of a ringing one
            slow_ += (e - slow_) * kSlow_;
            const bool hit = (start && sinceHit_ > 0.030f * fs_) || again;
            if (hit) onHit();

            // ---- the voices
            const bool noteMode = mode_ != 0;
            float sub = 0.0f;
            sub += lead_.voice(*this, noteMode || two_) * (leadLow_ * low_.y + (1.0f - leadLow_) * high_.y);
            sub += band_[0].voice(*this, noteMode || !two_) * (loLow_ * low_.y + (1.0f - loLow_) * high_.y) * loGain_;
            sub += band_[1].voice(*this, noteMode || !two_ || harmonic_) * high_.y;
            const float early = noteMode && sinceHit_ < 0.018f * fs_ ? 0.6f * near_ : 0.0f;         // the hit itself is heard before the bands are
            sub += noteVoice(noteMode ? std::max(e, early) : 0.0f, noteMode, hit) * (noteLow_ * low_.y + (1.0f - noteLow_) * high_.y);

            // ---- which way up: the sign that agrees with the dry lows
            pol_ += (polGoal_ - pol_) * k5_;
            if (std::fabs(polGoal_ - pol_) < 1e-4f) pol_ = polGoal_;
            sub *= pol_;
            if (bent_) sub = bends(sub);
            sub = floor_.high(sub);
            // both sides are compared as they will be heard: after the high-pass, through the same low-pass, so neither is turned against the other
            const float dryLow = dryLow_.low(0.5f * (dl + dr)), subLow = subLow_.low(sub);
            corr_ += dryLow * subLow * pol_; dd_ += dryLow * dryLow; ss_ += subLow * subLow;
            sub *= sub_.y;
            if (std::fabs(sub) < 1e-7f) sub = 0.0f;

            // ---- together: the sub and the boost are "what we add"
            const float keep = 1.0f - listen_.y;
            float yl = dl * keep + sub, yr = dr * keep + sub;
            if (boostG_.y != 0.0f) { yl += boostG_.y * boost_[0].band(yl); yr += boostG_.y * boost_[1].band(yr); }

            // ---- the ceiling: never over -1 dBFS, or over the peak that came in
            const float dp = std::max(std::fabs(l), std::fabs(r)) * keep;     // what came in: a high-pass may turn the same sound into higher peaks
            hold_ = dp > hold_ ? dp : hold_ + (dp - hold_) * kHold_;
            const float top = std::max(0.89f, hold_), peak = std::max(std::fabs(yl), std::fabs(yr));
            duck_ += (1.0f - duck_) * kRel_;
            if (duck_ > 0.99999f) duck_ = 1.0f;
            if (peak * duck_ > top) duck_ = top / peak;
            if (duck_ != 1.0f) { yl *= duck_; yr *= duck_; }

            const float w = mix_.y, g = out_.y;
            outL[i] = (l + w * (yl - l)) * g;
            outR[i] = (r + w * (yr - r)) * g;

            // ---- the picture
            colIn_ = std::max(colIn_, lead_.env);
            colSub_ = std::max(colSub_, std::fabs(sub));
            if (++colN_ >= colLen_) column();
        }
    }

private:
    float coef(float sec) const { return 1.0f - std::exp(-1.0f / (sec * fs_)); }

    // One listener: hears its lows, counts half cycles, sounds the octave below.
    struct Band
    {
        float b = 0, lobe = 0, lobe1 = 0, lobe2 = 0, lobe3 = 0, last = 1;     // the signal, the size of this half cycle and of the three before, its sign
        float since = 0, t1 = 0, t2 = 0, full1 = 0, f1 = 0, f2 = 0;      // samples since the last crossing; the last two half cycles
        float ap = 0, apG = 0.004f, env = 0, calm = 0, per = 0, open = 0, valid = 0, validGoal = 0, e = 0, f = 0;   // f in turns per sample, of the source
        int count = 0, steady = 0; bool gate = false, loose = false, dying = false;
        Osc now, old;

        void clear(float turns)
        {
            b = lobe = lobe1 = lobe2 = lobe3 = since = t1 = t2 = full1 = ap = env = calm = open = valid = validGoal = e = 0; last = 1; f = f1 = f2 = turns; per = 1.0f / turns; count = steady = 0; gate = loose = dying = false;
            now.clear(); old.clear(); now.inc = 0.5f * turns;
        }

        bool tick(Engine& g, float x)                    // true when a hit starts here
        {
            // loudness: the band and its quarter-turn-late copy make a steady envelope (all-pass tuned to the pitch)
            const float v = (x - ap) * apG, lp = v + ap;
            ap = lp + v;
            const float q = 2.0f * lp - x, r = std::sqrt(x * x + q * q);
            env += (r - env) * (r > env ? g.k15_ : g.k5_);
            // on a held note a calmer copy carries the sub, so the harmonics of the source do not shake it
            calm += (env - calm) * (steady > 5 && env > 0.6f * calm ? g.kRat_ : env > calm ? g.k1_ : g.k3_);
            if (env < 1e-9f) env = 0;

            since += 1.0f;
            bool crossed = false; float frac = 0;
            if ((x > 0.0f) != (b > 0.0f))
            {
                frac = std::fabs(x) / (std::fabs(x) + std::fabs(b) + 1e-20f);
                const float t = since - frac;
                if (lobe >= 0.25f * env)                 // a real half cycle ended
                {
                    t2 = t1; t1 = t; lobe3 = lobe2; lobe2 = lobe1; lobe1 = lobe; lobe = 0; since = frac; ++count; crossed = true;
                }
                else                                     // a wrinkle: the crossing before it was not one either
                {
                    since = frac + t + t1; t1 = t2; lobe = lobe1; lobe1 = lobe2; lobe2 = lobe3; --count;
                }
            }
            lobe = std::max(lobe, std::fabs(x));
            b = x;
            if (crossed)
            {
                const float full = t2 > 0.0f && t2 < 5.0f * t1 && t1 < 5.0f * t2 ? t1 + t2 : 2.0f * t1;
                const float half = 0.5f * full;
                // falling faster than any drum, or falling and off pitch or going sharp: the source has stopped, only the filters still ring
                dying = lobe1 < 0.50f * lobe3 || (lobe1 < 0.70f * lobe3 && std::fabs(full - full1) > 0.10f * full1) || (lobe1 < 0.92f * lobe3 && full < 0.985f * full1);
                // against the last lobe of the same side: harmonics make the two sides unequal
                steady = std::fabs(full - full1) < 0.15f * full1 ? steady + 1 : 0;
                full1 = full;
                per += (full - per) * (std::fabs(full - per) < 0.25f * per ? 0.12f : 1.0f);      // the calm average of the period
                validGoal = half < g.minHalf_ || half > g.maxHalf_ ? 0.0f : 1.0f;
                if (validGoal > 0.0f && !dying) { f2 = f1; f1 = f; f = 1.0f / full; }
            }
            else if (since > 1.3f * g.maxHalf_) validGoal = 0.0f;

            bool hit = false;
            if (!gate)
            {
                if (g.heard_ > g.thrOpen_ && env > 0.12f * g.heard_ && g.heard_ > 0.10f * g.wide_ && (g.low4_ > 0.0f || g.heard_ > 0.72f * g.near_) && since >= g.minHalf_ && since <= g.maxHalf_)
                {
                    gate = true; hit = true; valid = validGoal = 1.0f; count = 0; f1 = f2 = f;
                    last = x > 0.0f ? 1.0f : -1.0f;
                    old = old.a > now.a ? old : now;     // what still rang fades out while the new one starts
                    const float inc = 0.5f * f;
                    now.clear(); now.inc = inc; now.p = std::min(since * inc, 0.24f); now.sign = last; loose = false;
                }
            }
            else if (g.heard_ < g.thrOpen_ * 0.56f || g.heard_ < 0.025f * g.wide_ || (g.low4_ <= 0.0f && g.heard_ < 0.25f * g.near_)) gate = false;
            open += ((gate ? 1.0f : 0.0f) - open) * (gate ? g.k15_ : g.k3_);
            valid += (validGoal - valid) * g.k3_;
            e = calm * calm / (calm + g.knee_ + 1e-12f) * open * valid;                // quiet things get a little less than their share: no hard edge
            if (e < 1e-7f) e = 0;

            if (crossed && gate && validGoal > 0.0f)
            {
                if (dying || e < 0.5f * now.a)           // the tail is louder than the source: it rings on by itself, on the pitch it had
                {
                    if (dying && !loose) now.inc = 0.5f * f2;
                    loose = true;
                }
                else
                {
                    const float at = now.p - now.inc * frac;
                    if (loose) { count = (int)std::lround(at * 4.0f) & 3; loose = false; }
                    now.inc = 0.5f * f;
                    now.err = wrap((float)(count & 3) * 0.25f - (now.p - now.inc * frac));
                }
            }
            return hit;
        }

        float voice(Engine& g, bool muted)
        {
            const float want = muted ? 0.0f : e;
            if (want > now.a) now.a += (want - now.a) * g.k25_;
            else now.a = std::max(want, now.a * (muted ? 1.0f - g.k8_ : g.tail_));
            old.a -= old.a * g.k8_;
            float y = 0.0f;
            if (now.a > 1e-6f) y += g.turn(now, g.k3_); else now.a = 0.0f;
            if (old.a > 1e-6f) y += g.turn(old, 0.0f); else old.a = 0.0f;
            return y;
        }
    };

    inline float turn(Osc& o, float kErr)                // one sample of one oscillator
    {
        o.rate += (o.err * kErr - o.rate) * k15_;                 // two steps, so the pitch has no corner either
        if (o.turnRate <= 0.0f) o.turnRate = o.inc;
        o.turnRate += (o.inc - o.turnRate) * k3_;                 // a new pitch is reached by a short bend, not a corner
        const float d = kErr > 0.0f ? o.rate : 0.0f, dp = o.turnRate + d;
        o.err -= d; o.p += dp; o.soft += (o.a - o.soft) * k15_;      // no corner where a sub begins
        if (o.p >= 1.0f) o.p -= 1.0f;
        float ph = o.p;
        if (bent_)
        {
            o.drift += dp * (bendMul_ * (1.0f - droop_ * (o.age / (o.age + 0.35f * fs_))) - 1.0f) + mainsPull_ * (30.0f / fs_ - dp);
            o.drift = wrap(o.drift); o.age += 1.0f; ph += o.drift;
        }
        const float u = sine(ph);
        if (bent_ && leak_ > 0.0f) leakSum_ += (u > 0.0f ? 1.0f : -1.0f) * o.soft * o.sign;
        return shape_(u) * o.soft * o.sign;
    }

    float noteVoice(float want, bool on, bool hit)
    {
        Osc& now = note_; Osc& old = noteOld_;
        if (hit && on) { old = old.a > now.a ? old : now; now.clear(); now.p = 0.05f; }
        now.inc = noteInc_;
        if (want > now.a) now.a += (want - now.a) * k25_;
        else now.a = std::max(want, now.a * (on ? tail_ : 1.0f - k8_));
        old.a -= old.a * k8_;
        float y = 0.0f;
        if (now.a > 1e-6f) y += turn(now, 0.0f); else now.a = 0.0f;
        if (old.a > 1e-6f) y += turn(old, 0.0f); else old.a = 0.0f;
        return y;
    }

    void onHit()
    {
        // how the last hit's sub stood to the dry lows decides the sign of the next one
        if (hits_ > 0 && dd_ > 1e-9f && ss_ > 1e-9f) memory_ = 0.5f * memory_ + corr_ / std::sqrt(dd_ * ss_);
        corr_ = dd_ = ss_ = 0.0f; sinceHit_ = 0.0f; ++hits_; swap_ = !swap_;
        if (phase_ == 0) polGoal_ = memory_ < -0.02f ? -1.0f : memory_ > 0.02f ? 1.0f : polGoal_;
    }

    float bends(float sub)
    {
        if (leak_ > 0.0f) { square_ += (leakSum_ * pol_ - square_) * kLeak_; sub += 0.55f * leak_ * square_; }
        leakSum_ = 0.0f;
        if (rattleAmt_ > 0.0f)
        {
            const float a = std::fabs(sub);
            if (a < last_ && last_ > beforeLast_ && last_ > 0.02f) rattle_ = std::max(rattle_, last_);      // the cone turns round and hits the cage
            beforeLast_ = last_; last_ = a;
            rattle_ -= rattle_ * kRat_;
            sub += 9.0f * rattleAmt_ * rattleF_.band(rng_.next() * rattle_);
        }
        if (wobbleAmt_ > 0.0f)
        {
            wobble_ += (1.6f + 5.0f * wobbleAmt_) / fs_; if (wobble_ >= 1.0f) wobble_ -= 1.0f;
            sub *= 1.0f - wobbleAmt_ * (0.5f + 0.5f * sine(wobble_));
        }
        return sub;
    }

    void smooth()
    {
        for (Smooth* q : { &sub_, &low_, &high_, &boostG_, &tightOn_, &monoOn_, &listen_, &mix_, &out_ })
            if (q->y != q->target) { q->tick(kGain_); if (std::fabs(q->target - q->y) < 1e-5f) q->y = q->target; }
    }

    void control(const Settings& s)                      // every 16 samples
    {
        const float* v = s.v;
        auto off = [&](int p) { return isOffFast(p, v[p]); };
        if (v[kSub] != seen_[kSub]) sub_.target = off(kSub) ? 0.0f : dbToAmp(v[kSub]);
        if (v[kBoost] != seen_[kBoost]) boostG_.target = v[kBoost] < 0.05f ? 0.0f : dbToAmp(v[kBoost]) - 1.0f;
        if (v[kOutput] != seen_[kOutput]) out_.target = std::fabs(v[kOutput]) < 0.01f ? 1.0f : dbToAmp(v[kOutput]);
        if (v[kThresh] != seen_[kThresh]) { thrOpen_ = dbToAmp(v[kThresh]); knee_ = 0.25f * thrOpen_; }
        if (v[kTail] != seen_[kTail]) tail_ = std::exp(-6.9077553f / (0.001f * v[kTail] * fs_));
        if (v[kTune] != seen_[kTune])
        {
            const float hz = noteHz(v[kTune]), q = hz / 36.0f;
            noteInc_ = hz / fs_; noteLow_ = 1.0f / (1.0f + q * q * q * q);
        }
        if (v[kTight] != seen_[kTight]) { tightOn_.target = off(kTight) ? 0.0f : 1.0f; if (!off(kTight)) tightGoal_ = v[kTight]; }
        if (v[kMono] != seen_[kMono]) { monoOn_.target = off(kMono) ? 0.0f : 1.0f; if (!off(kMono)) monoGoal_ = v[kMono]; }
        low_.target = 0.01f * v[kLow]; high_.target = 0.01f * v[kHigh];
        listen_.target = v[kListen] >= 0.5f ? 1.0f : 0.0f;
        mix_.target = v[kOperate] >= 0.5f ? 0.01f * v[kMix] : 0.0f;
        mode_ = v[kMode] >= 0.5f ? 1 : 0;
        const int ph = (int)(v[kPhase] + 0.5f);
        if (ph != phase_) { phase_ = ph; polGoal_ = ph == 2 ? -1.0f : ph == 1 ? 1.0f : memory_ < 0.0f ? -1.0f : 1.0f; }
        for (int i = 0; i < kNumUser; ++i) seen_[i] = v[i];
        if (fresh_)
        {
            for (Smooth* q : { &sub_, &low_, &high_, &boostG_, &tightOn_, &monoOn_, &listen_, &mix_, &out_ }) q->y = q->target;
            drive_ = 0.01f * v[kDrive]; tightHz_ = tightGoal_; monoHz_ = monoGoal_; pol_ = polGoal_; tightSet_ = monoSet_ = -1.0f; fresh_ = false;
        }
        const float k = std::min(16.0f * kGain_, 1.0f);
        auto glide = [k](float& y, float goal, float near0) { y += (goal - y) * k; if (std::fabs(goal - y) < near0) y = goal; };
        glide(drive_, 0.01f * v[kDrive], 0.002f); glide(tightHz_, tightGoal_, 0.05f); glide(monoHz_, monoGoal_, 0.05f);
        shape_.set(drive_);
        if (tightHz_ != tightSet_) { tightSet_ = tightHz_; for (Svf& f : tight_) f.set(tightHz_, fs_, 0.7071068f); }
        if (monoHz_ != monoSet_) { monoSet_ = monoHz_; mono_.set(monoHz_, fs_, 0.7071068f); }
        for (Band* q : { &lead_, &band_[0], &band_[1] }) { Band& b = *q; const float w = 3.14159265f * b.f, t = w * (1.0f + w * w * 0.33333333f); b.apG = t / (1.0f + t); }

        // the lead listens to all the lows at once and is quickest; when the two bands hold two different notes, each sings its own
        const Band &lo = band_[0], &hi = band_[1];
        const float gap = std::min(std::fabs(lo.per - 2.0f * hi.per), std::fabs(lo.per - 3.0f * hi.per));
        harmonic_ = gap < (harmonic_ ? 0.025f : 0.015f) * lo.per;         // the second or third harmonic of the same bass, not another note
        const bool held = lo.gate && hi.gate && lo.steady > 7;
        const bool apart = held && (harmonic_ ? lo.env > 0.20f * hi.env
                                            : hi.steady > 7 && lo.per > 1.35f * hi.per && std::min(lo.env, hi.env) > 0.2f * std::max(lo.env, hi.env));
        twoFor_ = apart ? std::min(twoFor_ + 1, (int)(0.04f * fs_ / 16.0f)) : std::max(twoFor_ - 1, 0);
        if (twoFor_ == 0) two_ = false; else if (twoFor_ >= (int)(0.02f * fs_ / 16.0f)) two_ = true;
        const float p36 = 0.5f * lo.f * fs_ / 36.0f, back = harmonic_ ? std::min(1.0f + p36 * p36 * p36 * p36, 2.0f) : 1.0f;       // what the split took from it
        loGain_ += (back - loGain_) * std::min(16.0f * k5_, 1.0f); loLow_ += ((harmonic_ ? 1.0f / (1.0f + p36 * p36 * p36 * p36) : 1.0f) - loLow_) * std::min(16.0f * k5_, 1.0f);
        const float q36 = 0.5f * lead_.f * fs_ / 36.0f, share = 1.0f / (1.0f + q36 * q36 * q36 * q36);
        leadLow_ += (share - leadLow_) * std::min(16.0f * k5_, 1.0f);

        // ---- BENT
        const bool bent = v[kBend] >= 0.5f;
        if (bent)
        {
            leak_ = 0.01f * v[kLeak]; droop_ = 0.0085f * v[kDroop]; mainsPull_ = 0.0095f * v[kMains]; rattleAmt_ = 0.01f * v[kRattle]; wobbleAmt_ = 0.0095f * v[kWobble];
            const float skip = 0.01f * v[kSkip];
            if (skipLeft_ > 0) --skipLeft_;
            else
            {
                skipMul_ = 1.0f;
                if (skip > 0.0f && rng_.uni() < skip * 280.0f / fs_)         // about 17 slips a second at the top
                {
                    skipLeft_ = (int)((0.03f + 0.13f * rng_.uni()) * fs_ / 16.0f);
                    skipMul_ = rng_.uni() < 0.5f ? 0.5f : rng_.uni() < 0.5f ? 0.66666667f : 1.5f;
                }
            }
            const int chip = (int)(v[kChip] + 0.5f);
            bendMul_ = skipMul_ * (chip == 1 || (chip == 2 && swap_) ? 0.66666667f : 1.0f);
        }
        else if (wasBent_)                               // back to stock: nothing of the bends stays behind
        {
            leak_ = droop_ = mainsPull_ = rattleAmt_ = wobbleAmt_ = 0.0f; bendMul_ = skipMul_ = 1.0f; skipLeft_ = 0; square_ = rattle_ = leakSum_ = 0.0f;
            for (Osc* o : { &lead_.now, &lead_.old, &band_[0].now, &band_[0].old, &band_[1].now, &band_[1].old, &note_, &noteOld_ }) { o->p = o->p + o->drift; o->p -= std::floor(o->p); o->drift = 0.0f; }
        }
        bent_ = wasBent_ = bent;
    }
    static bool isOffFast(int p, float v) { const Control& c = kCtl[controlOf(p)]; return v <= c.lo + 0.01f; }

    void column()
    {
        const uint32_t c = screen_.count.load(std::memory_order_relaxed), at = c % (uint32_t)Screen::kRing;
        const float w = mix_.y > 0.0f ? 1.0f : 0.0f;
        screen_.colIn[at].store(ampToDb(colIn_), std::memory_order_relaxed);
        screen_.colSub[at].store(ampToDb(colSub_ * w), std::memory_order_relaxed);
        screen_.count.store(c + 1, std::memory_order_release);
        const bool nm = mode_ != 0;
        const Osc& one = nm ? note_ : lead_.now;
        const float share = nm ? noteLow_ : leadLow_, a = (two_ && !nm ? band_[0].now.a : one.a * share) * low_.y, b = (two_ && !nm ? band_[1].now.a : one.a * (1.0f - share)) * high_.y;
        screen_.ledLow.store(ampToDb(a * sub_.y * w), std::memory_order_relaxed);
        screen_.ledHigh.store(ampToDb(b * sub_.y * w), std::memory_order_relaxed);
        const Osc& o = nm || !two_ ? one : a > b ? band_[0].now : band_[1].now;
        const bool sounds = (a + b) * sub_.y * w > 0.004f;
        screen_.hz.store(sounds ? o.inc * fs_ * (bent_ ? bendMul_ : 1.0f) : 0.0f, std::memory_order_relaxed);
        colN_ = 0; colIn_ = colSub_ = 0.0f;
    }

    float fs_ = 48000.0f;
    Svf lp_[2], hp_, splitL_[2], splitH_[2], floor_, dryLow_, subLow_, near300_, rattleF_, boost_[2], tight_[2], mono_;
    Band lead_, band_[2];                                // all the lows; the lower and the upper band
    bool two_ = false; int twoFor_ = 0; bool harmonic_ = false; float leadLow_ = 0.5f, loLow_ = 1.0f, loGain_ = 1.0f;
    Osc note_, noteOld_;
    Shape shape_;
    float k1_ = 0, k15_ = 0, k25_ = 0, k3_ = 0, k5_ = 0, k8_ = 0, kGain_ = 0, kWide_ = 0, kNear_ = 0, nearG_ = 0, nearAp_ = 0, kHold_ = 0, kRel_ = 0, kSlow_ = 0, kRat_ = 0, kLeak_ = 0;
    float minHalf_ = 0, maxHalf_ = 0;
    int tick_ = 0, colLen_ = 3428, colN_ = 0;
    bool fresh_ = true;
    float seen_[kNumUser] = {};                          // what the coefficients were last worked out for
    Smooth sub_, low_, high_, boostG_, tightOn_, monoOn_, listen_, mix_, out_;
    float thrOpen_ = 0.01f, knee_ = 0.0025f, tail_ = 0.999f, noteInc_ = 0.001f, noteLow_ = 0.5f, drive_ = 0;
    float tightGoal_ = 30, tightHz_ = 30, tightSet_ = -1, monoGoal_ = 100, monoHz_ = 100, monoSet_ = -1;
    int mode_ = 0, phase_ = 0, hits_ = 0;
    float nearLate_ = 0, nearSince_ = 0, nearTop_ = 0, nearSlope_ = 0, nearWas_ = 0, steep_ = 0, low4_ = 0;
    float wide_ = 0, near_ = 0, heard_ = 0, slow_ = 0, sinceHit_ = 0, hold_ = 0, duck_ = 1, pol_ = 1, polGoal_ = 1, corr_ = 0, dd_ = 0, ss_ = 0, memory_ = 0;
    // BENT
    bool bent_ = false, wasBent_ = false, swap_ = false;
    float leak_ = 0, droop_ = 0, mainsPull_ = 0, rattleAmt_ = 0, wobbleAmt_ = 0, bendMul_ = 1, skipMul_ = 1;
    int skipLeft_ = 0;
    float wobble_ = 0, rattle_ = 0, square_ = 0, leakSum_ = 0, last_ = 0, beforeLast_ = 0;
    Rng rng_{ 0x5b2u };
    float colIn_ = 0, colSub_ = 0;
    Screen screen_;
};

}  // namespace sub
#endif
