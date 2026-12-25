// Subz.cpp - Subz: puts a new octave under kicks, 808s and basses, the way the subharmonic boxes of the 1970s discos did.
// Insert effect for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The sound is in src/sub_engine.h (signal flow in its header); the parameter list, the value texts and the programs are in
// src/sub_params.h. This file feeds the engine and moves the lamps, the note and the low-end picture. Those are read-only
// parameters appended after the controls; nothing in the sound reads them.
//
// Threads: a screen thread writes and announces those parameters. The picture is written like a radar screen: one new column
// about 14 times a second and a gap of two dark columns in front of it, so at most 6 of its 76 values change at a time.
// Lamps and note move at most 15 and 8 times a second: under 150 announcements a second, and none in silence. process()
// never calls the host (the exception: the short report after a preset pick, gc_preset_report.h) and shares only relaxed
// atomics with the screen thread.
//
// prepare() / reset() may arrive on another thread while process() runs, so they only raise a flag.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "sub_engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace sub;

class Subz : public mpc::Plugin
{
public:
    Subz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        knob(kOutput);
        addParam(boolParam("operate", "Operate", true));           // out: the input, bit for bit
        for (int p = kBoost; p <= kTail; ++p) knob(p);
        list("mode", "Mode", { "Follow", "Note" }, 0);             // an octave under the source, or every hit rings Tune's note
        knob(kTune); knob(kDrive);
        list("phase", "Phase", { "Auto", "Plus", "Minus" }, 0);    // which way up the sub stands: Auto never thins the low end
        knob(kTight); knob(kMono);
        addParam(boolParam("listen", "Listen", false));            // only the sub
        knob(kThresh); knob(kMix);
        for (int p = kSkip; p <= kWobble; ++p) knob(p);            // BENT
        list("b_chip", "Chip", { "Two", "Three", "Swap" }, 0);
        addParam(boolParam("bend", "Bend", false));
        auto show = [this](const char* i, const char* n, float lo, float hi) { Param p = floatParam(i, n, lo, hi, lo, "", 4); p.automatable = false; addParam(p); };
        show("d_note", "Note", 0, 1); show("d_hz", "Hz", 0, 1);
        show("d_led_lo", "24-36 Lamps", 0, 1); show("d_led_hi", "36-56 Lamps", 0, 1); show("d_lamp", "Synthesize", 0, 1);
        char id[16], name[20];
        for (int i = 0; i < kColumns; ++i) { std::snprintf(id, sizeof id, "d_i%02d", i); std::snprintf(name, sizeof name, "In %d", i + 1); show(id, name, 0, 1); }
        for (int i = 0; i < kColumns; ++i) { std::snprintf(id, sizeof id, "d_s%02d", i); std::snprintf(name, sizeof name, "Low %d", i + 1); show(id, name, 0, 1); }
        if (numParams() != kNumParams) mpc::log("Subz: parameter count mismatch");
        for (const Prog& p : kProgs)
        {
            std::vector<float> v((size_t)kNumParams, 0.0f);
            std::copy(p.v, p.v + kNumUser, v.begin());
            addProgram(p.name, v);
        }
        for (int i = 0; i < kNumUser; ++i)                         // the grids, so process() needs no pow()
        {
            const int c = controlOf(i);
            if (c < 0) continue;
            grid_[i].resize((size_t)kCtl[c].steps);
            for (int k = 0; k < kCtl[c].steps; ++k) grid_[i][(size_t)k] = valueAt(kCtl[c], k);
        }
        std::fill(std::begin(shown_), std::end(shown_), -1.0f);
    }

    ~Subz() override { stopScreen(); }

    // Called by the entry point below: the thread never sees a half-built or half-deleted plugin.
    void startScreen()
    {
#if !defined(__wasm__)
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
#endif
    }
    void stopScreen()
    {
        { std::lock_guard<std::mutex> lk(mutex_); stop_.store(true); }
        wake_.notify_all();
        if (screen_.joinable()) screen_.join();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
    }
    void reset() override
    {
        resetPending_.store(true, std::memory_order_release);
        resync_.store(true, std::memory_order_release);            // a load: show everything again
    }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double fs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (fs > 0.0) { engine_.prepare((float)fs); resetPending_.store(false, std::memory_order_relaxed); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        if (ctx.numInputs < 1 || ctx.numOutputs < 1) return;
        Settings s;
        for (int i = 0; i < kNumUser; ++i)
            s.v[i] = grid_[i].empty() ? get(i) : grid_[i][(size_t)gridStep(i)];
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        for (int pos = 0; pos < ctx.numFrames; pos += kScratch)
        {
            const int n = std::min(kScratch, ctx.numFrames - pos);
            engine_.process(s, inL + pos, inR + pos, ctx.outputs[0] + pos, ctx.numOutputs > 1 ? ctx.outputs[1] + pos : scratch_, n);
        }
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char b[16];
        if (index == kNote)
        {
            const int k = (int)std::lround(v * (float)(kNoteSteps - 1));
            out = k > 0 ? noteName(kNoteBase + k, reinterpret_cast<char (&)[8]>(b)) : "--";
            return true;
        }
        if (index == kHz)
        {
            const float hz = v * kHzHi;
            if (hz < 5.0f) out = "-- Hz"; else { std::snprintf(b, sizeof b, "%.1f Hz", (double)hz); out = b; }
            return true;
        }
        if (index >= kNumUser) { out.clear(); return true; }
        const int c = controlOf(index);
        if (c < 0) return false;
        out = textOf(kCtl[c], valueAt(kCtl[c], stepOf(kCtl[c], v)));
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Subz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 'u', 'b', 'z');   // == "uid" in plugin.json
        i.version = 1000;                                 // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void knob(int p)
    {
        const Control& k = kCtl[controlOf(p)];
        addParam(mpc::floatParam(k.id, k.name, k.lo, k.hi, k.def, "", 2, k.skew));
    }
    void list(const char* id, const char* name, std::vector<std::string> items, int def) { addParam(mpc::choiceParam(id, name, std::move(items), def)); }
    int gridStep(int i) const
    {
        const int last = (int)grid_[i].size() - 1;
        return std::min(std::max((int)(getNormalised(i) * (float)last + 0.5f), 0), last);
    }

    // ---- screen thread ----
    static constexpr int kShownCount = kNumParams - kNumUser;

    void screenLoop()
    {
        std::unique_lock<std::mutex> lk(mutex_);
        while (!stop_.load())
        {
            wake_.wait_for(lk, std::chrono::milliseconds(30), [this] { return stop_.load(); });
            if (!stop_.load()) screenTick();
        }
    }

    void show(int p, float norm)       // announced only when it changed (or something else wrote it)
    {
        const int i = p - kNumUser;
        if (getNormalised(p) == norm && shown_[i] == norm) return;
        setNormalised(p, norm);
        shown_[i] = norm;
        notifyHostParameterChanged(p);
    }

    static int lit(float db) { return db > -12.0f ? 3 : db > -22.0f ? 2 : db > -32.0f ? 1 : 0; }
    static float row(float db) { return std::floor(clampf((db - kPicLo) / (kPicHi - kPicLo), 0, 1) * (float)kColRows + 0.5f) / (float)kColRows; }

    void screenTick()
    {
        const bool again = resync_.exchange(false, std::memory_order_acq_rel);
        Screen& sc = engine_.screen();
        ++beat_;
        if (again)
        {
            std::fill(std::begin(shown_), std::end(shown_), -1.0f);
            for (int i = 0; i < kColumns; ++i) { show(kColIn0 + i, 0.0f); show(kColSub0 + i, 0.0f); }
            quiet_ = 1000; note_ = 0; hz_ = 0;
            lastCount_ = sc.count.load(std::memory_order_acquire);
        }
        if (again || beat_ % 2 == 0)                               // every 60 ms: the lamps
        {
            const float lo = sc.ledLow.load(std::memory_order_relaxed), hi = sc.ledHigh.load(std::memory_order_relaxed);
            show(kLedLow, (float)lit(lo) / (float)kLeds); show(kLedHigh, (float)lit(hi) / (float)kLeds);
            show(kLamp, std::max(lo, hi) > -36.0f ? 1.0f : 0.0f);
        }
        if (again || beat_ % 4 == 0)                               // eight times a second: the note, kept for a second and a half
        {
            const float hz = sc.hz.load(std::memory_order_relaxed);
            if (hz > 5.0f)
            {
                quiet_ = 0; hz_ = std::min((int)std::lround(hz * 10.0f), (int)(kHzHi * 10.0f));
                note_ = std::min(std::max((int)std::lround(69.0f + 12.0f * std::log2(hz / 440.0f)) - kNoteBase, 1), kNoteSteps - 1);
            }
            else if (++quiet_ > 12) note_ = hz_ = 0;
            show(kNote, (float)note_ / (float)(kNoteSteps - 1)); show(kHz, (float)hz_ / (kHzHi * 10.0f));
        }
        const uint32_t count = sc.count.load(std::memory_order_acquire);
        if (count - lastCount_ > (uint32_t)kColumns) lastCount_ = count - 1;       // a jump (a restart): go on from here
        for (; lastCount_ != count; ++lastCount_)
        {
            const uint32_t at = lastCount_ % (uint32_t)Screen::kRing; const int x = (int)(sweep_++ % (uint32_t)kColumns);
            show(kColIn0 + x, row(sc.colIn[at].load(std::memory_order_relaxed)));
            show(kColSub0 + x, row(sc.colSub[at].load(std::memory_order_relaxed)));
            for (int g = 1; g <= 2; ++g) { const int d = (x + g) % kColumns; show(kColIn0 + d, 0.0f); show(kColSub0 + d, 0.0f); }
        }
    }

    static constexpr int kScratch = 1024;
    Engine engine_;
    std::vector<float> grid_[kNumUser];
    std::atomic<double> pendingFs_{ 44100.0 };
    std::atomic<bool> resetPending_{ false };
    float scratch_[kScratch] = {};

    // screen thread only, apart from the atomics
    float shown_[kShownCount];
    uint32_t lastCount_ = 0, beat_ = 0, sweep_ = 0;
    int quiet_ = 1000, note_ = 0, hz_ = 0;

    std::thread screen_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> stop_{ false }, resync_{ false };
};

// Entry: GC_PLUGIN_ENTRY's (gc_preset_report.h), plus the screen thread: started once the plugin object is completely
// built, stopped on effClose before it is deleted.
namespace {
VstIntPtr subzDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effClose && e != nullptr && e->object != nullptr)
        static_cast<Subz*>(static_cast<mpc::Plugin*>(e->object))->stopScreen();
    return gc::PresetReporting<Subz>::dispatcher(e, opcode, index, value, ptr, opt);
}
}  // namespace

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    AEffect* e = gc::PresetReporting<Subz>::create(host);
    if (e == nullptr) return nullptr;
    e->dispatcher = &subzDispatcher;
    if (e->object != nullptr) static_cast<Subz*>(static_cast<mpc::Plugin*>(e->object))->startScreen();
    return e;
}
#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host) { return VSTPluginMain(host); }
#endif
