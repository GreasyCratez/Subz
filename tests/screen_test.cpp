// screen_test.cpp - Subz: the displays, end to end. Plays kicks through the real plugin object at real speed with a fake
// host that counts announcements, then silence. SPDX-License-Identifier: MIT
#include "../src/Subz.cpp"

static std::atomic<int> told{ 0 };
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{ if (op == audioMasterAutomate) told.fetch_add(1); return op == audioMasterVersion ? 2400 : 0; }

int main()
{
    int bad = 0;
    auto check = [&](bool ok, const char* what, double got) { if (!ok) ++bad; std::printf("%s  %-62s %8.2f\n", ok ? "ok  " : "FAIL", what, got); };
    AEffect* e = VSTPluginMain(hostCall);
    auto call = [&](VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0) { return e->dispatcher(e, op, i, v, p, o); };
    call(effOpen); call(effSetSampleRate, 0, 0, nullptr, 48000.0f); call(effSetBlockSize, 0, 128); call(effMainsChanged, 0, 1);
    std::vector<float> l(128), r(128); float* io[2] = { l.data(), r.data() };
    int n = 0; float in = 0, sub = 0, lamp = 0, lampLow = 1, ledLo = 0; int gap = 0, looks = 0;
    auto run = [&](double sec, float amp)
    {
        const auto t0 = std::chrono::steady_clock::now(); const int from = n;
        while (n - from < (int)(sec * 48000))
        {
            for (int i = 0; i < 128; ++i, ++n) l[(size_t)i] = r[(size_t)i] = amp * std::exp(-(float)(n % 24000) / 6000.0f) * std::sin((float)(n % 24000) * 6.2831853f * 55.0f / 48000.0f);
            e->processReplacing(e, io, io, 128);
            float a = 0, b = 0; int dark = 0;
            for (int i = 0; i < kColumns; ++i) { const float x = e->getParameter(e, kColIn0 + i); a = std::max(a, x); b = std::max(b, e->getParameter(e, kColSub0 + i)); dark += x == 0.0f; }
            in = std::max(in, a); sub = std::max(sub, b); gap += dark >= 2; ++looks;
            lamp = std::max(lamp, e->getParameter(e, kLamp)); lampLow = std::min(lampLow, e->getParameter(e, kLamp)); ledLo = std::max(ledLo, e->getParameter(e, kLedLow));
            std::this_thread::sleep_until(t0 + std::chrono::duration<double>((n - from) / 48000.0));
        }
    };
    char text[64] = {};
    auto shown = [&](int p) { std::fill(text, text + 64, '\0'); call(effGetParamDisplay, p, 0, text); return std::string(text); };
    run(1.0, 0.5f); in = sub = lamp = ledLo = 0; lampLow = 1; gap = looks = 0;
    told = 0; run(4.0, 0.5f); const int busy = told;
    check(in > 0.6f, "the picture: what came in, tallest column", in); check(sub > 0.4f, "the picture: the new sub, tallest column", sub);
    check(gap > looks * 9 / 10, "the picture always has its dark gap, share of looks", (double)gap / looks);
    check(lamp == 1.0f && lampLow == 0.0f, "the lamp goes on and off with the hits", lamp - lampLow);
    check(ledLo > 0.6f, "the 24-36 lamps light", ledLo);
    check(shown(kNote) == "A0", ("the note under a 55 Hz kick is A0, shown: " + shown(kNote)).c_str(), 0);
    check(std::fabs(std::atof(shown(kHz).c_str()) - 27.5) < 0.31, "and in Hz", std::atof(shown(kHz).c_str()));
    check(busy > 40 && busy < 4 * 200, "announcements a second, playing", busy / 4.0);
    run(6.0, 0.0f); told = 0; run(2.0, 0.0f);
    check(told == 0, "announcements in two seconds of silence", told);
    check(shown(kNote) == "--", "no note at rest", 0);
    e->setParameter(e, kOperate, 0.0f); lamp = sub = 0; run(1.5, 0.5f); lamp = sub = 0; run(1.0, 0.5f);
    check(lamp == 0.0f, "Operate out: the lamp stays dark", lamp);
    call(effMainsChanged, 0, 0); call(effClose);
    std::printf("screen: %d failed\n", bad);
    return bad ? 1 : 0;
}
