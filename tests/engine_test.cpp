// Moonbitz's own checks. MIT (c) 2026 GreasyCratez.
#include "common.h"
static int fails = 0, checks = 0;
static void check(bool ok, const char* what, double v = 0)
{
    checks++; if (!ok) fails++;
    std::printf("%s %-70s %.4f\n", ok ? "  ok  " : " FAIL ", what, v);
}
typedef std::vector<std::pair<int, float>> Sets;
static void setAll(Host& h, const Sets& s) { for (auto& p : s) h.set(p.first, p.second); }
static double rms(const Stereo& s, double from, double to)
{
    double e = 0; size_t n = 0;
    for (size_t i = size_t(from * SR); i < size_t(to * SR) && i < s.l.size(); i++) { e += double(s.l[i]) * s.l[i] + double(s.r[i]) * s.r[i]; n += 2; }
    return std::sqrt(e / std::max<size_t>(1, n));
}
static double db(double v) { return 20 * std::log10(v + 1e-12); }
// Goertzel magnitude
static double tone(const Buf& b, double f, double from, double to)
{
    const size_t a = size_t(from * SR), z = std::min(b.size(), size_t(to * SR));
    double re = 0, im = 0;
    for (size_t i = a; i < z; i++) { const double w = .5 - .5 * std::cos(2 * M_PI * double(i - a) / double(z - a)); re += b[i] * w * std::cos(2 * M_PI * f * i / SR); im += b[i] * w * std::sin(2 * M_PI * f * i / SR); }
    return 4 * std::sqrt(re * re + im * im) / double(z - a);
}
static double peakFreq(const Buf& b, double lo, double hi, double from, double to)
{
    double best = lo, bv = 0;
    for (double f = lo; f <= hi; f *= 1.004) { const double m = tone(b, f, from, to); if (m > bv) { bv = m; best = f; } }
    return best;
}
// frequency from rising zero crossings inside the loud parts of one second
static double zeroFreq(const Buf& b, double from)
{
    const size_t a = size_t(from * SR); float pk = 0; for (size_t i = a; i < a + 44100; i++) pk = std::max(pk, std::fabs(b[i]));
    double sum = 0; int n = 0; size_t last = 0;
    for (size_t i = a; i < a + 44100; i++)
        if (b[i - 1] <= 0 && b[i] > 0 && std::fabs(b[i + 10]) > pk * .4f) { if (last && i - last < 200) { sum += double(i - last); n++; } last = i; }
    return n ? SR * n / sum : 0.0;
}
static Stereo burst(float f, float amp, float len, float total)
{
    Stereo s = sine(f, amp, total);
    for (size_t i = 0; i < s.l.size(); i++) { const float t = i / SR; const float g = t > len ? 0.f : std::min(1.f, std::min(t * 500.f, (len - t) * 500.f)); s.l[i] *= g; s.r[i] *= g; }
    return s;
}
static const Sets kRepOnly_ = {{pAmbience, 0}, {pCrush, 0}, {pSRate, 0}, {pRLevel, 50}, {pNoise, 0}};
static const Sets kRoomOnly = {{pRepeater, 0}, {pNoise, 0}};

// flip one control on and back while a quiet steady sine plays; the largest lone second difference near the change
// against the same window with the setting standing still
static double jolt(const Stereo& s, size_t from, size_t to)
{
    double m = 0;
    for (size_t i = std::max<size_t>(from, 2); i < to && i < s.l.size(); i++) m = std::max(m, std::fabs(double(s.l[i]) - 2.0 * s.l[i - 1] + s.l[i - 2]));
    return m;
}
static double worstClick = 0;
static void clickTest(const char* name, const Sets& base, int param, float a, float b, double limit = 1.0)
{
    const Stereo in = sine(220.f, .2f, 4.f);
    const size_t t1 = 66150, t2 = 110250;
    Host moved; setAll(moved, base); moved.set(param, a);
    const Stereo o = moved.run(in, 64, [&](size_t s) { if (s >= t1 && s < t1 + 64) moved.set(param, b); if (s >= t2 && s < t2 + 64) moved.set(param, a); });
    Host ha; setAll(ha, base); ha.set(param, a); const Stereo sa = ha.run(in, 64);
    Host hb; setAll(hb, base); hb.set(param, b); const Stereo sb = hb.run(in, 64);
    double worst = 0;
    for (size_t t : {t1, t2}) {
        const double still = std::max(jolt(sa, t - 4000, t + 12000), jolt(sb, t - 4000, t + 12000));
        worst = std::max(worst, jolt(o, t, t + 12000) / (still + .0006));
    }
    worstClick = std::max(worstClick, worst / limit);
    char what[96]; std::snprintf(what, sizeof what, "click: %s", name);
    check(worst < 2.0 * limit && finite(o), what, worst);
}

int main()
{
    mpc::ScopedDenormalsOff noDenormals;
    std::printf("== dry path\n");
    {
        Host h; h.set(pRepeater, 0); h.set(pAmbience, 0);
        const Stereo in = guitar(2.f); const Stereo o = h.run(in, 97);
        check(o.l == in.l && o.r == in.r, "both sections off: bit-exact dry");
        Host z; z.set(pRLevel, 0); z.set(pVLevel, 0);
        const Stereo o2 = z.run(in, 301);
        check(o2.l == in.l && o2.r == in.r, "both on, both levels 0: bit-exact dry");
        Host k; k.set(pRLevel, 0); k.set(pVLevel, 0); k.set(pKillRep, 1);
        check(peak(k.run(in)) == 0.f, "Kill Dry (repeater), levels 0: silence");
        Host k2; k2.set(pRLevel, 0); k2.set(pVLevel, 0); k2.set(pKillAmb, 1);
        check(peak(k2.run(in)) == 0.f, "Kill Dry (ambience), levels 0: silence");
    }
    std::printf("== clock\n");
    check(std::fabs(mb::clockHz(0) - 1000) < 1 && std::fabs(mb::clockHz(.5f) - 36000) < 1 && std::fabs(mb::clockHz(1) - 72000) < 1, "Clock 1k / 36k / 72k at left, noon, right", mb::clockHz(.5f));
    {
        double at36 = 0;
        for (float c : {50.f, 100.f, 22.f, 8.f}) {
            Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pClock, c); h.set(pTime, 40); h.set(pFeedback, 0);
            Stereo in = burst(1000, .5f, .01f, 12.f);
            const Stereo o = h.run(in);
            size_t first = 0; const float pk = peak(o);
            for (size_t i = 0; i < o.l.size(); i++) if (std::fabs(o.l[i]) > pk * .5f) { first = i; break; }
            const double sec = first / SR;
            const double want = mb::timeTicks(.4f) / double(mb::clockHz(c * .01f));
            char what[96]; std::snprintf(what, sizeof what, "delay at Clock %.0f (want %.4f s)", c, want);
            check(std::fabs(sec - want) < .003 + want * .02, what, sec);
            if (c == 50) at36 = sec;
        }
        check(at36 > 0, "delay present at 36k", at36);
    }
    {   // stored sound bends with the clock
        Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pTime, 60); h.set(pFeedback, 100);
        Stereo in = burst(400, .4f, .12f, 8.f);
        const Stereo o = h.run(in, 64, [&](size_t s) { if (s >= size_t(4 * SR) && s < size_t(4 * SR) + 64) h.set(pClock, 75); });
        const double a = zeroFreq(o.l, 2.0), b = zeroFreq(o.l, 6.0);
        const double want = mb::clockHz(.75f) / mb::clockHz(.5f);
        check(std::fabs(b / a - want) < .02, "held loop: pitch ratio follows the clock ratio", b / a);
    }
    std::printf("== repeater\n");
    {
        Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pTime, 60); h.set(pFeedback, 100);
        const Stereo o = h.run(burst(440, .4f, .6f, 60.f));
        const double d = db(rms(o, 56, 60)) - db(rms(o, 2, 6));
        check(std::fabs(d) < 1.5, "Feedback full: the loop holds for a minute (dB change)", d);
        Host h2; setAll(h2, kRepOnly_); h2.set(pKillRep, 1); h2.set(pTime, 60); h2.set(pFeedback, 45);
        const Stereo o2 = h2.run(burst(440, .4f, .6f, 12.f));
        check(db(rms(o2, 9, 12)) < -70, "Feedback 45: repeats die away (dB at 9-12 s)", db(rms(o2, 9, 12)));
    }
    {
        Host a; setAll(a, kRepOnly_); a.set(pKillRep, 1); a.set(pCrush, 100); a.set(pFeedback, 0);
        const Stereo oa = a.run(burst(440, .4f, .1f, 2.f));
        check(rms(oa, .3, 2) < 1e-4, "Crush at Dry: no delay heard", rms(oa, .3, 2));
        Host b; setAll(b, kRepOnly_); b.set(pKillRep, 1); b.set(pCrush, 0); b.set(pFeedback, 0);
        const Stereo ob = b.run(burst(440, .4f, .1f, 2.f));
        check(rms(ob, 0, .1) < 1e-3 && rms(ob, .3, 1.2) > .005, "Crush at Delay: only the delayed sound", rms(ob, .3, 1.2));
    }
    {
        double prev = 0; bool up = true; double last = 0;
        for (float r : {0.f, 40.f, 70.f, 100.f}) {
            Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pCrush, 100); h.set(pSRate, r);
            const Stereo o = h.run(sine(700, .3f, 2.f));
            double other = 0;                        // energy that is not the 700 Hz itself
            const double f0 = tone(o.l, 700, .5, 2);
            const double all = rms(o, .5, 2) * std::sqrt(2.0);
            other = std::sqrt(std::max(0.0, all * all - f0 * f0)) / (all + 1e-9);
            if (r > 0 && other < prev - .02) up = false;
            prev = other; last = other;
        }
        check(up && last > .25, "Sample Rate: more reduction clockwise (share of images at full)", last);
    }
    std::printf("== ambience\n");
    {
        double t[4] = {0}; int k = 0;
        for (float d : {0.f, 35.f, 70.f, 100.f}) {
            Host h; setAll(h, kRoomOnly); h.set(pKillAmb, 1); h.set(pDiffusion, d); h.set(pFilter, 100); h.set(pVLevel, 50);
            const Stereo o = h.run(burst(330, .4f, .5f, 14.f));
            t[k] = db(rms(o, 6, 7)) - db(rms(o, .7, 1.2));
            char what[80]; std::snprintf(what, sizeof what, "Diffusion %.0f: tail after 6 s against 1 s (dB)", d);
            check(finite(o) && peak(o) < 1.f, what, t[k]);
            k++;
        }
        check(t[0] < t[1] && t[1] < t[2] && t[2] < t[3], "Diffusion lengthens the tail");
        check(t[3] > -15, "Diffusion full: near infinite (dB lost in 5 s)", t[3]);
        double lo = 0, hi = 0;
        for (float d : {5.f, 90.f}) {
            Host h; setAll(h, kRoomOnly); h.set(pKillAmb, 1); h.set(pDiffusion, d); h.set(pFilter, 100);
            const Stereo o = h.run(burst(440, .4f, 2.f, 6.f));
            auto band = [&](double f0) { double e = 0; for (double f = f0 - 30; f <= f0 + 30; f += .5) { const double m = tone(o.l, f, 2.5, 4.5); e += m * m; } return std::sqrt(e); };
            const double oct = band(880), fun = band(440);
            if (d > 50) std::printf("     octave/fundamental at 90: %.3f  (level %.4f)\n", oct / fun, fun);
            (d < 50 ? lo : hi) = oct / (fun + 1e-9);
        }
        check(hi > lo * 2, "shimmer: the octave grows with Diffusion (octave / fundamental)", hi);
        Host h; setAll(h, kRoomOnly); h.set(pKillAmb, 1); h.set(pDiffusion, 60);
        const Stereo o = h.run(burst(440, .4f, .05f, 1.f));
        check(rms(o, 0, .08) < .002, "long pre-delay: nothing in the first 80 ms", rms(o, 0, .08));
        double prev = -1; bool up = true;
        for (float f : {10.f, 45.f, 100.f}) {
            Host g; setAll(g, kRoomOnly); g.set(pKillAmb, 1); g.set(pFilter, f); g.set(pDiffusion, 40);
            const Stereo w = g.run(guitar(3.f));
            double hf = 0; for (double hz = 2000; hz < 6000; hz *= 1.06) hf += tone(w.l, hz, .5, 3);
            if (hf < prev) up = false;
            prev = hf;
        }
        check(up, "Filter opens clockwise", prev);
    }
    std::printf("== sequencer\n");
    {
        auto semi = [](int mode, int step, uint32_t c, float base) { return 12.0 * std::log2(mb::stepRatio(mode, step, c, base, 1)); };
        auto seqIs = [&](int mode, int step, float base, std::vector<double> want) {
            for (size_t i = 0; i < want.size(); i++) if (std::fabs(semi(mode, step, uint32_t(i), base) - want[i]) > .01) return false;
            return true;
        };
        check(seqIs(mb::kUp2, 6, 8000, {0, 7, 0, 7}), "Up 2");
        check(seqIs(mb::kUp3, 6, 8000, {0, 7, 14, 0}), "Up 3");
        check(seqIs(mb::kUp4, 6, 4000, {0, 7, 14, 21, 0}), "Up 4");
        check(seqIs(mb::kDown2, 3, 36000, {0, -3, 0}), "Down 2");
        check(seqIs(mb::kDown3, 3, 36000, {0, -3, -6, 0}), "Down 3");
        check(seqIs(mb::kDown4, 3, 36000, {0, -3, -6, -9, 0}), "Down 4");
        check(seqIs(mb::kUpMax, 11, 9000, {0, 12, 24, 36, 0}), "Up to max (9k: three octaves)");
        check(seqIs(mb::kDownMin, 11, 8000, {0, -12, -24, -36, 0}), "Down to min (8k: three octaves)");
        check(seqIs(mb::kUpDown, 6, 36000, {0, 7, 0, -7, 0}), "Up-down 4");
        check(seqIs(mb::kUpDownMax, 11, 9000, {0, 12, 24, 36, 24, 12, 0, -12, -24, -36, -24, -12, 0}) || seqIs(mb::kUpDownMax, 11, 9000, {0, 12, 24, 36, 24, 12, 0, -12, -24, -36}), "Up-down to the limits");
        check(seqIs(mb::kUp4, 11, 72000, {0, 0, 0, 0}), "at the top clock an up step does not happen");
        check(seqIs(mb::kDown4, 11, 1000, {0, 0, 0, 0}), "at the bottom clock a down step does not happen");
        bool inside = true, all = true;
        for (int m = 0; m < mb::kModes; m++) for (int st = 0; st < 12; st++) for (float base : {1000.f, 3000.f, 36000.f, 60000.f, 72000.f}) for (uint32_t c = 0; c < 200; c++) {
            const float f = base * mb::stepRatio(m, st, c, base, 9);
            if (f < 999.f || f > 72080.f) inside = false;
            if (m == mb::kRandom && std::fabs(12 * std::log2(f / base)) > mb::kSemis[st] + .01f) all = false;
        }
        check(inside, "no mode leaves 1k..72k");
        check(all, "Random stays within Step Size");
        static const float want[12] = {.25f, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12};
        bool iv = true; for (int i = 0; i < 12; i++) if (std::fabs(semi(mb::kUp2, i, 1, 8000) - want[i]) > .01) iv = false;
        check(iv, "the twelve intervals");
        check(std::fabs(mb::stepSeconds(0) - 2) < 1e-3 && std::fabs(mb::stepSeconds(1) - .005) < 1e-5, "Rate 2 s .. 5 ms", mb::stepSeconds(1));
    }
    auto countAfter = [](Host& h, float sec) { h.run(silence(sec)); return h.p->core().stepCount(); };
    {
        Host h; h.set(pSeq, 1); h.set(pRate, 30); const uint32_t c = countAfter(h, 10.f);
        check(std::abs(int(c) - int(10 / mb::stepSeconds(.3f))) <= 1, "steps at the Rate knob (in 10 s)", c);
        for (double bpm : {80.0, 120.0, 160.0}) for (bool playing : {false, true}) {
            Host t; t.bpm = bpm; t.playing = playing; t.set(pSeq, 1); t.set(pSeqClock, 1); t.set(pDivision, 4);
            const uint32_t n = countAfter(t, 6.f); const int want = int(6.0 * bpm / 60.0 / .5);
            char what[96]; std::snprintf(what, sizeof what, "Tempo 1/8 at %.0f bpm, transport %s (in 6 s)", bpm, playing ? "playing" : "stopped");
            check(std::abs(int(n) - want) <= 1, what, n);
        }
        Host m; m.set(pSeq, 1); m.set(pSeqClock, 2); int v = 0;
        m.run(silence(1.f), 64, [&](size_t s) { if (s % 8192 == 0 && s > 0 && v < 5) { m.set(pStepKey, float(++v & 1)); } });
        check(m.p->core().stepCount() == 5, "Manual: one step per press", m.p->core().stepCount());
        {   // on the MPC's clock a press moves the pattern on by one, between two beats
            uint32_t n[2];
            for (int k = 0; k < 2; k++) {
                Host t; t.bpm = 120; t.playing = true; t.set(pSeq, 1); t.set(pSeqClock, mb::kTempoRun);
                t.run(silence(3.1f), 128, [&](size_t at) { if (k && at == 128 * 200) t.set(pStepKey, 1); });
                n[k] = t.p->core().stepCount();
            }
            check(n[1] == n[0] + 1, "Step also moves on while synced", double(n[1]) - n[0]);
        }
        {   // fresh: no sound of its own at the middle clock; a bypassed pedal is silent at 1 kHz too
            Host f; check(peak(f.run(silence(3.f))) < 1e-5f, "Init is silent with no input", 0);
            Host b; b.set(pClock, 0); b.set(pRepeater, 0); b.set(pAmbience, 0); b.run(silence(.5f));
            check(peak(b.run(silence(2.f))) < 2e-4f, "bypassed sections make no clock noise", peak(b.run(silence(1.f))));
        }
        Host tap; tap.set(pSeq, 1); int k = 0;
        tap.run(silence(1.6f), 64, [&](size_t s) { if (s >= size_t(k + 1) * 11025 && k < 4) { tap.set(pTap, float((k + 1) & 1)); k++; } });
        const uint32_t a = tap.p->core().stepCount(); tap.run(silence(5.f)); const uint32_t b = tap.p->core().stepCount();
        check(std::abs(int(b - a) - 20) <= 1, "Tap at 0.25 s: 20 steps in 5 s", double(b - a));
        tap.set(pRate, 0); const uint32_t c0 = tap.p->core().stepCount(); tap.run(silence(6.f));
        check(tap.p->core().stepCount() - c0 <= 3, "turning Rate takes over from Tap", tap.p->core().stepCount() - c0);
        Host off; off.set(pSeq, 0); off.run(silence(2.f));
        check(off.p->core().ratioNow() == 1.f, "Sequencer off: the clock is the knob", off.p->core().ratioNow());
    }
    {   // the sequencer really bends what is stored
        Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pTime, 60); h.set(pFeedback, 100); h.set(pClock, 30); h.set(pStep, 11); h.set(pMode, 0); h.set(pRate, 5);
        const Stereo o = h.run(burst(300, .4f, 1.5f, 10.f), 64, [&](size_t s) { if (s >= size_t(3 * SR) && s < size_t(3 * SR) + 64) h.set(pSeq, 1); });
        const float per = mb::stepSeconds(.05f);
        const double a = peakFreq(o.l, 150, 1200, 3.1, 3.0 + per - .1), b = peakFreq(o.l, 150, 1200, 3.1 + per, 3.0 + 2 * per - .1);
        check(std::fabs(b / a - 2.0) < .04, "an octave step: stored sound an octave up", b / a);
    }
    std::printf("== clock moves, noise, bends\n");
    for (int mv = 0; mv < 3; mv++) {
        auto delayAt = [&](float clock) {
            Host h; setAll(h, kRepOnly_); h.set(pKillRep, 1); h.set(pTime, 40); h.set(pFeedback, 0); h.set(pMoves, float(mv)); h.set(pClock, clock);
            const Stereo o = h.run(burst(1000, .5f, .01f, 3.f));
            const float pk = peak(o);
            for (size_t i = 0; i < o.l.size(); i++) if (std::fabs(o.l[i]) > pk * .5f) return i / double(SR);
            return 0.0;
        };
        const double r = delayAt(20) / delayAt(50);
        const bool follows = mv != 2;
        check(follows ? r > 2 : std::fabs(delayAt(20) - mb::timeTicks(.4f) / 32000.0) < .004, mv == 0 ? "Moves Both: repeater follows" : mv == 1 ? "Moves Repeater: repeater follows" : "Moves Ambience: repeater stays at 32k", r);
    }
    {
        Host h; const Stereo o = h.run(silence(3.f));
        check(peak(o) == 0.f, "silent input, clock at noon: silence", peak(o));
        Host l; l.set(pClock, 4); const Stereo n = l.run(silence(3.f));
        check(peak(n) > .002f && peak(n) < .3f, "below 8 kHz the clock adds noise", peak(n));
        Host q; q.set(pClock, 4); q.set(pNoise, 0);
        check(peak(q.run(silence(3.f))) == 0.f, "Clock Noise 0: silent", 0);
    }
    for (int prog : {0, 3, 22}) {
        const Stereo in = guitar(4.f);
        Host a; a.program(prog); a.set(bBend, 0);
        Host b; b.program(prog); b.set(bBend, 0); for (int i = bJitter; i < bBend; i++) b.set(i, 100);
        const Stereo x = a.run(in), y = b.run(in);
        check(x.l == y.l && x.r == y.r, "Bend off: bit-identical with every bend knob up", prog);
    }
    for (int i = bJitter; i < bBend; i++) {
        const Stereo in = guitar(4.f);
        Sets base = {{pFeedback, 70}, {pSeq, 1}};
        Host a; setAll(a, base); Host b; setAll(b, base); b.set(bBend, 1); b.set(i, 80);
        const Stereo x = a.run(in), y = b.run(in);
        double e = 0, r = 0; for (size_t k = 0; k < x.l.size(); k++) { e += double(x.l[k] - y.l[k]) * (x.l[k] - y.l[k]); r += double(x.l[k]) * x.l[k]; }
        char what[64]; std::snprintf(what, sizeof what, "bend %d is heard (difference dB)", i - bJitter + 1);
        check(10 * std::log10(e / r + 1e-20) > -30 && finite(y), what, 10 * std::log10(e / r + 1e-20));
    }
    std::printf("== 60 s at the extremes\n");
    for (int k = 0; k < 6; k++) {
        Host h;
        const Sets all = {{pRLevel, 100}, {pVLevel, 100}, {pFeedback, 100}, {pDiffusion, 100}, {pFilter, k & 1 ? 100.f : 35.f}, {pClock, k < 2 ? 0.f : k < 4 ? 50.f : 100.f},
                          {pSeq, float(k & 1)}, {pStep, 11}, {pMode, k < 3 ? 9.f : 10.f}, {pRate, 100}, {pTime, k & 2 ? 0.f : 100.f}, {pSRate, k >= 4 ? 100.f : 0.f},
                          {pCrush, k == 3 ? 100.f : 0.f}, {bBend, k == 5 ? 1.f : 0.f}, {bCross, 100}, {bStarve, 50}, {bRot, 100}, {bStuck, 100}, {bWhine, 100}, {bJitter, 100}};
        setAll(h, all);
        Stereo in = guitar(60.f); const Stereo dr = drums(60.f);
        for (size_t i = 0; i < in.l.size(); i++) { in.l[i] = clampf2(in.l[i] + dr.l[i]); in.r[i] = in.l[i]; }
        const Stereo o = h.run(in, 128, [&](size_t s) { if (s % 44100 < 128) h.set(pTime, float((s / 44100 * 37) % 101)); });
        char what[64]; std::snprintf(what, sizeof what, "extreme %d: finite, peak", k);
        check(finite(o) && peak(o) <= 1.f, what, peak(o));
        const Stereo tail = h.run(silence(2.f));
        check(finite(tail), "  tail finite", rms(tail, 0, 2));
    }
    std::printf("== robustness\n");
    {
        Host h; Stereo in = guitar(1.f); in.l[500] = std::nanf(""); in.r[900] = INFINITY; in.l[1500] = 1e30f;
        const Stereo o = h.run(in); const Stereo p = h.run(guitar(1.f));
        bool ok = finite(p); for (size_t i = 2000; i < o.l.size(); i++) if (!std::isfinite(o.l[i])) ok = false;
        check(ok, "NaN / Inf / huge input does not stick");
        Host a, b; const Stereo g = guitar(2.f);
        const Stereo x = a.run(g, 32), y = b.run(g, 512);
        double d = 0; for (size_t i = 0; i < x.l.size(); i++) d = std::max(d, std::fabs(double(x.l[i]) - y.l[i]));
        check(d < 1e-6, "same sound at 32 and 512 frame blocks (largest difference)", d);
        Host r; const Stereo in2 = sine(220, .2f, 3.f);
        const Stereo o2 = r.run(in2, 64, [&](size_t s) { if (s >= 88200 && s < 88264) r.p->reset(); });
        check(jolt(o2, 88000, 92000) < jolt(o2, 80000, 88000) * 2 + .0006, "reset() does not click", jolt(o2, 88000, 92000));
    }
    std::printf("== clicks (lone jolt at a change / the same setting standing still)\n");
    {
        const Sets q = {{pFeedback, 55}, {pNoise, 0}, {pSRate, 0}, {pCrush, 0}};      // reducer off: its staircase is a jolt by design
        const Sets seq = {{pSeq, 1}, {pFeedback, 55}, {pRate, 30}};
        clickTest("Volume", q, pOutput, 0, -12);
        clickTest("Step Size", seq, pStep, 6, 11, 2.0);
        clickTest("Mode", seq, pMode, 2, 6, 2.0);
        clickTest("Rate", seq, pRate, 30, 60, 2.0);
        clickTest("Clock", q, pClock, 50, 70);
        clickTest("Clock down", q, pClock, 50, 25);
        clickTest("Crush", q, pCrush, 0, 100);
        clickTest("Sample Rate", q, pSRate, 0, 60, 2.0);
        clickTest("Repeat Level", q, pRLevel, 20, 90);
        clickTest("Time", q, pTime, 72, 40);
        clickTest("Feedback", q, pFeedback, 30, 100);
        clickTest("Reverb Level", q, pVLevel, 0, 100);
        clickTest("Diffusion", q, pDiffusion, 10, 100);
        clickTest("Filter", q, pFilter, 100, 20);
        clickTest("Sequencer", q, pSeq, 0, 1, 2.0);
        clickTest("Repeater", q, pRepeater, 1, 0);
        clickTest("Ambience", q, pAmbience, 1, 0);
        clickTest("Tap", seq, pTap, 0, 1);
        clickTest("Kill Dry Rep", q, pKillRep, 0, 1);
        clickTest("Kill Dry Amb", q, pKillAmb, 0, 1);
        clickTest("Seq Clock", seq, pSeqClock, 0, 2, 2.0);
        clickTest("Division", {{pSeq, 1}, {pSeqClock, 1}}, pDivision, 4, 6, 2.0);
        clickTest("Step", {{pSeq, 1}, {pSeqClock, 2}}, pStepKey, 0, 1, 2.0);
        clickTest("Clock Moves", {{pClock, 25}, {pNoise, 0}}, pMoves, 0, 1);
        clickTest("Step Glide", seq, pGlide, 0, 80, 2.0);
        clickTest("Width", q, pWidth, 0, 100);
        clickTest("Clock Noise", {{pClock, 8}}, pNoise, 0, 100, 3.0);
        clickTest("Tails", {{pFeedback, 80}, {pRepeater, 0}, {pAmbience, 0}}, pTails, 1, 0);
        const Sets bent = {{bBend, 1}, {pFeedback, 55}, {pNoise, 0}};
        clickTest("Bend", {{bStarve, 30}, {bJitter, 30}, {pNoise, 0}}, bBend, 0, 1, 3.0);
        clickTest("Jitter", bent, bJitter, 0, 60);
        clickTest("Cross", bent, bCross, 0, 70);
        clickTest("Slip", {{bBend, 1}, {pSeq, 1}, {pRate, 30}}, bSlip, 0, 70, 2.0);
    }
    std::printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
