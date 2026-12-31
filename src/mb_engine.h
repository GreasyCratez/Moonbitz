// mb_engine.h - Moonbitz: a clock-bent repeater, sample reducer, shimmer and clock step sequencer.
//
// SIGNAL FLOW
//   in L/R -> dry (host rate, untouched) ------------------------------------------+
//   mono -> [clock A: repeater line -> Crush blend (line / input) -> reducer] -> x Repeat Level
//   section 1 out (dry + repeats), mono -> [clock B: pre-delay -> diffusers -> 8-line room <- octave shimmer]
//   -> low-pass with resonant spots -> x Reverb Level.  Kill Dry removes the dry of a section.
//
// The two bracketed blocks live in their own CLOCK DOMAIN: a virtual clock (1 kHz .. 72 kHz) decides when each
// DSP tick happens (several per host sample, or one in forty). Delay time, reverb time, bandwidth and the pitch of
// what is already stored all follow the clock by themselves, as on a chip whose crystal is bent.
// The sequencer multiplies that clock by musical intervals.
//
// Everything is allocated in the constructor. SPDX-License-Identifier: MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mb {

static const float kClockLo = 1000.f, kClockMid = 36000.f, kClockHi = 72000.f, kFixed = 32000.f;
static const int kDivs = 10, kModes = 11, kSteps = 12;
static const float kSemis[kSteps] = {0.25f, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12};
static const float kBeats[kDivs] = {4.f, 2.f, 1.f, .75f, .5f, 1.f / 3.f, .25f, 1.f / 6.f, .125f, .0625f};
enum { kUp2, kUp3, kUp4, kUpMax, kDown2, kDown3, kDown4, kDownMin, kUpDown, kUpDownMax, kRandom };
enum { kRateRun, kTempoRun, kManualRun };
enum { kBoth, kRepOnly, kAmbOnly };

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float fin(float v) { return (v > -64.f && v < 64.f) ? v : 0.f; }          // NaN / Inf / wild input out
// transparent up to .75, then bends towards 1.25 (keeps a held loop exact)
inline float soft(float x)
{
    const float a = std::fabs(x);
    if (a <= .75f) return x;
    const float o = (a - .75f) * 2.f;
    const float y = .75f + .5f * o / (1.f + o);
    return x < 0 ? -y : y;
}
inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }

inline float clockHz(float knob01)                       // 0 -> 1k, .5 -> 36k, 1 -> 72k
{
    const float k = clampf(knob01, 0.f, 1.f);
    return k <= .5f ? kClockLo + (kClockMid - kClockLo) * k * 2.f : kClockMid + (kClockHi - kClockMid) * (k - .5f) * 2.f;
}
inline float stepSeconds(float rate01) { return 2.f * std::pow(.0025f, clampf(rate01, 0.f, 1.f)); }      // 2 s .. 5 ms
inline int timeTicks(float t01) { return int(400.f * std::pow(81.92f, clampf(t01, 0.f, 1.f)) + .5f); }   // 400 .. 32768
inline float roomSeconds(float d01) { const float d = clampf(d01, 0.f, 1.f); return .7f * std::pow(64.f, d * d * .4f + d * .6f); }   // at 36 kHz
inline float filterHz(float f01) { return 250.f * std::pow(64.f, clampf(f01, 0.f, 1.f)); }              // at 36 kHz
inline float fxGain(float v01) { const float v = clampf(v01, 0.f, 1.f); return 2.f * v * std::sqrt(v) * (.55f + .45f * v); }

// ---- sequencer: the step (in intervals above the base) is a pure function of the step counter ----------------------
inline void stepLimits(float baseHz, float semis, int& kLo, int& kHi)
{
    const float per = semis / 12.f;
    kHi = int(std::floor(std::log2(kClockHi / baseHz) / per + 1e-4f));
    kLo = -int(std::floor(std::log2(baseHz / kClockLo) / per + 1e-4f));
    kHi = std::max(0, std::min(kHi, 600));
    kLo = std::min(0, std::max(kLo, -600));
}
// returns the clock multiplier
inline float stepRatio(int mode, int stepIndex, uint32_t count, float baseHz, uint32_t seed)
{
    const float semis = kSemis[std::max(0, std::min(kSteps - 1, stepIndex))];
    if (mode == kRandom)
    {
        if (count == 0) return 1.f;
        const float u = float(hash32(count * 2654435761u + seed) >> 8) / 8388608.f - 1.f;
        const float f = clampf(baseHz * std::pow(2.f, u * semis / 12.f), kClockLo, kClockHi);
        return f / baseHz;
    }
    int lo, hi;
    stepLimits(baseHz, semis, lo, hi);
    int k = 0;
    switch (mode)
    {
    case kUp2: case kUp3: case kUp4: k = std::min(int(count % uint32_t(mode - kUp2 + 2)), hi); break;
    case kDown2: case kDown3: case kDown4: k = std::max(-int(count % uint32_t(mode - kDown2 + 2)), lo); break;
    case kUpMax: k = int(count % uint32_t(hi + 1)); break;
    case kDownMin: k = -int(count % uint32_t(1 - lo)); break;
    case kUpDown: { static const int s[4] = {0, 1, 0, -1}; k = std::max(lo, std::min(hi, s[count & 3])); break; }
    case kUpDownMax:
    {
        const int span = hi - lo;
        if (span <= 0) break;
        int p = int((count + uint32_t(-lo)) % uint32_t(2 * span));          // starts at the base, going up
        k = lo + (p <= span ? p : 2 * span - p);
        break;
    }
    default: break;
    }
    return std::pow(2.f, float(k) * semis / 12.f);
}

struct Settings
{
    float outGain = 1.f;
    int step = 6, mode = kUp4, run = kRateRun, division = 4, moves = kBoth;
    float rate = .3f, clock = .5f, crush = .15f, srate = .2f, rlevel = .5f, time = .7f, fb = .45f;
    float vlevel = .45f, diff = .55f, filter = .75f, glide = 0.f, width = 0.f, noise = .5f;
    bool seq = false, repeater = true, ambience = true, killRep = false, killAmb = false, tails = true;
    bool tap = false, stepKey = false;      // key values: every change is one press
    bool tempoValid = false, ppqValid = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
    // bends (all 0 when Bend is off)
    float jitter = 0, stuck = 0, rot = 0, whine = 0, cross = 0, starve = 0, slip = 0;
};

// two-pole state-variable low-pass (TPT)
struct Svf
{
    float g = 0, k = 1.414f, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(float norm, float q)        // norm = cutoff / rate
    {
        g = std::tan(3.14159265f * clampf(norm, .0005f, .47f));
        k = 1.f / q;
        a1 = 1.f / (1.f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float lp(float x)
    {
        const float v3 = x - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.f * v1 - s1;
        s2 = 2.f * v2 - s2;
        return v2;
    }
    void clear() { s1 = s2 = 0; }
};

// A clocked block seen from the host's sample grid: feeds it input read between the host samples at each tick (cubic)
// and integrates its outputs over the host sample. Fast clocks join the ticks with straight lines (clean); slow ones
// hold each tick's value (the staircase of a starved converter), blended by `grit`.
struct Domain
{
    float phase = 0, x0 = 0, x1 = 0, x2 = 0, held[2] = {0, 0}, prev[2] = {0, 0};
    template <class Core> void run(float ratio, float grit, float in, float* out, Core core)
    {
        // Catmull-Rom between x1 and x2 (one host sample late)
        const float c1 = .5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2.f * x2 - .5f * in, c3 = .5f * (in - x0) + 1.5f * (x1 - x2);
        const float soft = 1.f - grit;
        float pos = 0.f, a0 = 0.f, a1 = 0.f;
        const float inv = 1.f / ratio;
        float p = phase, next = (1.f - phase) * inv;
        while (next <= 1.f)
        {
            const float dt = next - pos, k = (1.f - .5f * (p + 1.f)) * soft;
            a0 += (held[0] + (prev[0] - held[0]) * k) * dt;
            a1 += (held[1] + (prev[1] - held[1]) * k) * dt;
            pos = next;
            prev[0] = held[0];
            prev[1] = held[1];
            core(((c3 * pos + c2) * pos + c1) * pos + x1, held);
            next += inv;
            p = 0.f;
        }
        const float dt = 1.f - pos, p1 = clampf(p + dt * ratio, 0.f, 1.f), k = (1.f - .5f * (p + p1)) * soft;
        a0 += (held[0] + (prev[0] - held[0]) * k) * dt;
        a1 += (held[1] + (prev[1] - held[1]) * k) * dt;
        phase = p1;
        x0 = x1;
        x1 = x2;
        x2 = in;
        out[0] = a0;
        out[1] = a1;
    }
    void clear() { phase = 0; x0 = x1 = x2 = held[0] = held[1] = prev[0] = prev[1] = 0; }
};

// two one-pole low-passes: no ringing, so it can follow a moving clock without leaving anything in the delay line
struct Lp2
{
    float a = 1, s1 = 0, s2 = 0;
    void set(float norm) { a = 1.f - std::exp(-6.2831853f * clampf(norm, .0005f, 1.5f) * 1.45f); }   // -3 dB at norm
    float lp(float x)
    {
        s1 += a * (x - s1);
        s2 += a * (s1 - s2);
        return s2;
    }
    void clear() { s1 = s2 = 0; }
};

struct Line
{
    std::vector<float> b;
    uint32_t mask = 0, w = 0;
    void alloc(int size) { b.assign(size_t(size), 0.f); mask = uint32_t(size - 1); w = 0; }
    float tap(int d) const { return b[(w - uint32_t(d)) & mask]; }
    void push(float x) { b[w & mask] = x; ++w; }
};

class Engine
{
public:
    Engine()
    {
        rep.alloc(1 << 16);
        pre.alloc(1 << 13);
        for (int i = 0; i < 4; i++) ap[i].alloc(1 << 11);
        for (int i = 0; i < 8; i++) fdn[i].alloc(1 << 13);
        shift.alloc(1 << 13);
        for (int i = 0; i < 512; i++) win[i] = std::sin(3.14159265f * float(i) / 512.f);
        clearAll();
    }

    void prepare(float rate) { fs = clampf(rate, 22050.f, 192000.f); snap = true; }
    void reset() { resync = true; }     // after a program pick or state load: keys re-read, sequencer restarts

    void clearAll()
    {
        std::fill(rep.b.begin(), rep.b.end(), 0.f);
        std::fill(pre.b.begin(), pre.b.end(), 0.f);
        for (auto& a : ap) std::fill(a.b.begin(), a.b.end(), 0.f);
        for (auto& a : fdn) std::fill(a.b.begin(), a.b.end(), 0.f);
        std::fill(shift.b.begin(), shift.b.end(), 0.f);
        repDom.clear();
        verbDom.clear();
    }

    // for tests and the skin-free read-outs
    float clockNow() const { return lastClock; }
    float ratioNow() const { return mult; }
    uint32_t stepCount() const { return count; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (resync) { lastTap = s.tap; lastStepKey = s.stepKey; count = 0; extra = 0; acc = 0; tapPeriod = 0; lastRate = s.rate; resync = false; }
        keys(s);
        const float msc = 1.f - std::exp(-1.f / (.006f * fs));        // 6 ms
        const float clk = 1.f - std::exp(-1.f / (.025f * fs));        // the clock knob's glide
        if (snap)
        {
            snap = false;
            ctl = 0;
            logClock = std::log(clockHz(s.clock));
            gDry1 = (s.killRep && s.repeater) ? 0.f : 1.f; gDry2 = (s.killAmb && s.ambience) ? 0.f : 1.f; gIn1 = s.repeater; gIn2 = s.ambience;
            gRep = fxGain(s.rlevel); gVerb = fxGain(s.vlevel); gOut = s.outGain;
            gMute1 = (s.repeater || s.tails) ? 1.f : 0.f; gMute2 = (s.ambience || s.tails) ? 1.f : 0.f; mult = 1.f;
            curN = tgtN = timeTicks(s.time); fade = 0;
            fbNow = fbGain(s); crushNow = s.crush; widthNow = s.width;
        }
        const float tDry1 = (s.killRep && s.repeater) ? 0.f : 1.f;
        const float tDry2 = (s.killAmb && s.ambience) ? 0.f : 1.f;
        const float tIn1 = s.repeater ? 1.f : 0.f, tIn2 = s.ambience ? 1.f : 0.f;
        const float tMute1 = (s.repeater || s.tails) ? 1.f : 0.f, tMute2 = (s.ambience || s.tails) ? 1.f : 0.f;
        const float tRep = fxGain(s.rlevel), tVerb = fxGain(s.vlevel);
        const float target = std::log(clockHz(s.clock));
        const float baseHz = clockHz(s.clock);

        const float stepSec = period(s);
        const float slew = 1.f - std::exp(-1.f / (std::max(.0002f, s.glide * s.glide * stepSec) * fs));
        const bool locked = s.seq && s.run == kTempoRun && s.ppqValid && s.tempoValid && s.playing && s.bpm > 1.0;
        const double beatStep = kBeats[std::max(0, std::min(kDivs - 1, s.division))];
        const double ppqPerSample = s.bpm / (60.0 * fs);
        if (s.moves != shownMoves) shownMoves = s.moves;

        for (int i = 0; i < n; i++)
        {
            const float l = fin(inL[i]), r = fin(inR[i]);

            // ---- clock and sequencer
            logClock += clk * (target - logClock);
            float want = 1.f;
            if (s.seq)
            {
                if (locked)
                {
                    const double p = s.ppq + i * ppqPerSample;
                    count = (p > 0 ? uint32_t(p / beatStep + 1e-6) : 0u) + extra;
                }
                else if (s.run != kManualRun)
                {
                    acc += 1.f / (stepSec * fs);
                    if (acc >= 1.f) { acc -= 1.f; ++count; }
                }
                if (count != ratioCount || s.mode != ratioMode || s.step != ratioStep || baseHz != ratioBase || s.slip != ratioSlip)
                {
                    ratioCount = count; ratioMode = s.mode; ratioStep = s.step; ratioBase = baseHz; ratioSlip = s.slip;
                    uint32_t c = count;
                    if (s.slip > 0 && (hash32(count + 77u) & 255) < s.slip * 200.f) c = hash32(count) % 16u;      // bend: wrong step
                    ratio = stepRatio(s.mode, s.step, c, baseHz, 0x51ed270bu);
                }
                want = ratio;
            }
            else { count = 0; extra = 0; acc = 0; ratioCount = ~0u; }
            mult += slew * (want - mult);
            if (std::fabs(mult - want) < 1e-5f) mult = want;

            float hz = std::exp(logClock) * mult;
            if (s.jitter > 0)
            {
                if (--jitterLeft <= 0) { jitterLeft = int(fs * .004f) + int(rnd() % 400u); jitterTo = (rndf()) * s.jitter * s.jitter * .35f; }
                jitterNow += .004f * (jitterTo - jitterNow);
                hz *= 1.f + jitterNow;
            }
            hz = clampf(hz, kClockLo, kClockHi);
            lastClock = hz;
            const float hz1 = s.moves == kAmbOnly ? kFixed : hz;
            const float hz2 = s.moves == kRepOnly ? kFixed : hz;

            if (ctl-- <= 0)
            {
                ctl = 15;
                preLp1.set(std::min(20000.f, hz1 * .55f) / fs);
                post1.set(std::min(30000.f, hz1 * .70f) / fs);
                preLp2.set(std::min(18000.f, hz2 * .50f) / fs);
                post2L.set(std::min(24000.f, hz2 * .65f) / fs);
                post2R.a = post2L.a;
                tickControls(s);
            }

            gDry1 += msc * (tDry1 - gDry1); gDry2 += msc * (tDry2 - gDry2);
            gIn1 += msc * (tIn1 - gIn1); gIn2 += msc * (tIn2 - gIn2);
            gMute1 += msc * (tMute1 - gMute1); gMute2 += msc * (tMute2 - gMute2);
            gRep += msc * (tRep - gRep); gVerb += msc * (tVerb - gVerb);
            gOut += msc * (s.outGain - gOut);
            crushNow += msc * (s.crush - crushNow); widthNow += msc * (s.width - widthNow);
            settle(gDry1, tDry1); settle(gDry2, tDry2); settle(gOut, s.outGain); settle(gMute1, tMute1); settle(gMute2, tMute2);

            const float mono = .5f * (l + r);

            // ---- section 1: repeater and reducer at clock A
            float w1[2];
            const float x1 = preLp1.lp(mono * gIn1);
            repDom.run(hz1 / fs, grit(hz1), x1, w1, [&](float x, float* h) { repTick(s, hz1, x, h); });
            const float rep1 = post1.lp(w1[0]) * gRep * gMute1;

            const float d1L = l * gDry1 + rep1, d1R = r * gDry1 + rep1;

            // ---- section 2: ambience at clock B
            float w2[2];
            const float x2 = preLp2.lp(.5f * (d1L + d1R) * gIn2);
            verbDom.run(hz2 / fs, grit(hz2), x2, w2, [&](float x, float* h) { verbTick(s, hz2, x, h); });
            const float a = post2L.lp(w2[0]), b = post2R.lp(w2[1]);
            const float mid = .5f * (a + b), side = .5f * (a - b) * widthNow * 1.6f;
            const float vL = (mid + side) * gVerb * gMute2, vR = (mid - side) * gVerb * gMute2;
            lastWet = .5f * (vL + vR);

            float yL = d1L * gDry2 + vL, yR = d1R * gDry2 + vR;
            yL *= gOut; yR *= gOut;
            outL[i] = ceiling(yL);
            outR[i] = ceiling(yR);
        }
        lastRate = s.rate;
    }

private:
    float fs = 44100.f;
    bool snap = true, resync = true;
    int ctl = 0;
    // clock + sequencer
    float logClock = std::log(kClockMid), mult = 1.f, ratio = 1.f, lastClock = kClockMid, acc = 0, ratioBase = 0, ratioSlip = 0;
    uint32_t count = 0, extra = 0, ratioCount = ~0u;
    int ratioMode = -1, ratioStep = -1, shownMoves = 0;
    bool lastTap = false, lastStepKey = false;
    float tapPeriod = 0, lastRate = .3f;
    uint32_t tapClock = 0;
    bool tapArmed = false;
    // gains
    float gDry1 = 1, gDry2 = 1, gIn1 = 1, gIn2 = 1, gMute1 = 1, gMute2 = 1, gRep = 0, gVerb = 0, gOut = 1, crushNow = 0, widthNow = 0, fbNow = 0;
    Domain repDom, verbDom;
    Lp2 preLp1, post1, preLp2, post2L, post2R;
    Svf tone, toneS;
    // repeater
    Line rep;
    int curN = 8000, tgtN = 8000, oldN = 8000, fade = 0;
    static const int kFade = 192;
    float dcIn = 0, dcOut = 0, held = 0, holdAcc = 1, loopLp = 0, holdStep = 1, inGain1 = 1;
    // ambience
    Line pre, ap[4], fdn[8], shift;
    float damp[8] = {0}, shPos = 0, shimLp = 0, shimHp = 0, lineGain[8] = {0}, verbIn = .5f, shimAmt = 0, fbVerb = 0, lastWet = 0;
    float win[512];
    float toneNorm = .2f, toneQ = .7f, toneMake = 1.f;
    // bends
    uint32_t rng = 0x1234abcdu;
    int jitterLeft = 0;
    float jitterTo = 0, jitterNow = 0, whinePh = 0;

    uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    float rndf() { return float(int32_t(rnd())) * (1.f / 2147483648.f); }
    static float grit(float hz) { return clampf((26000.f - hz) / 18000.f, 0.f, 1.f); }
    static void settle(float& v, float t) { if (std::fabs(v - t) < 1e-4f) v = t; }
    static float ceiling(float x)        // the plugin's own roof: untouched below .97
    {
        const float a = std::fabs(x);
        if (a <= .97f) return x;
        const float o = a - .97f;
        const float y = .97f + .029f * o / (o + .029f);
        return x < 0 ? -y : y;
    }

    void keys(const Settings& s)
    {
        if (s.stepKey != lastStepKey) { lastStepKey = s.stepKey; if (s.seq) { ++count; ++extra; } }      // in Tempo it shifts the pattern between two beats
        if (s.tap != lastTap)
        {
            lastTap = s.tap;
            const float sec = float(tapClock) / fs;
            if (tapArmed && sec > .03f && sec < 4.f) { tapPeriod = tapPeriod > 0 && std::fabs(sec - tapPeriod) < .25f * tapPeriod ? .5f * (sec + tapPeriod) : sec; acc = 0; }
            tapArmed = true;
            tapClock = 0;
        }
        if (s.rate != lastRate) { tapPeriod = 0; lastRate = s.rate; }
    }

    float period(const Settings& s)
    {
        if (s.run == kTempoRun)
        {
            const double bpm = s.tempoValid && s.bpm > 1.0 ? s.bpm : 120.0;
            return float(kBeats[std::max(0, std::min(kDivs - 1, s.division))] * 60.0 / bpm);
        }
        return tapPeriod > 0 ? tapPeriod : stepSeconds(s.rate);
    }

    static float fbGain(const Settings& s)
    {
        const float f = clampf(s.fb, 0.f, 1.f);
        if (f >= .99f) return 1.f;
        return f * (1.04f - .06f * f);      // 45 -> .46, 80 -> .79, 98 -> .96
    }

    void tickControls(const Settings& s)
    {
        tapClock += 16;
        const bool hold = s.fb >= .99f;
        fbNow += .08f * ((s.repeater ? fbGain(s) : std::min(fbGain(s), .9f)) - fbNow);
        if (hold && s.repeater && std::fabs(fbNow - 1.f) < .002f) fbNow = 1.f;
        inGain1 += .08f * ((hold ? .3f : 1.f) - inGain1);
        tgtN = timeTicks(s.time);
        const float r = clampf(s.srate, 0.f, 1.f);
        holdStep = 1.f / (1.f + 47.f * r * r);
        // the room
        const float t60 = roomSeconds(s.diff);
        float mean = 0;
        for (int i = 0; i < 8; i++)
        {
            const float g = std::pow(10.f, -3.f * float(kLine[i]) / (kClockMid * t60));
            lineGain[i] += .1f * (std::min(g, .9992f) - lineGain[i]);
            mean += lineGain[i] * .125f;
        }
        verbIn = std::max(.16f, std::sqrt(std::max(0.f, 1.f - mean * mean)));
        const float d = clampf(s.diff, 0.f, 1.f);
        shimAmt += .1f * (d * (.12f + .42f * d) - shimAmt);
        // the low-pass with its three resonant spots
        const float f = clampf(s.filter, 0.f, 1.f);
        auto bump = [&](float c) { const float x = (f - c) * 14.f; return 1.f / (1.f + x * x * x * x); };
        const float q = .707f + 3.2f * (bump(.35f) + bump(.57f) + bump(.78f));
        toneNorm += .02f * (filterHz(f) / kClockMid - toneNorm);
        toneQ += .02f * (q - toneQ);
        tone.set(toneNorm, toneQ);
        toneS.set(std::min(.45f, toneNorm * 1.6f), .707f);
        toneMake = 1.f / std::sqrt(toneQ / .707f);
    }

    void repTick(const Settings& s, float hz, float x, float* h)
    {
        // DC out of the input (the loop itself stays exact so a held loop holds)
        dcOut = x - dcIn + .9995f * dcOut;
        dcIn = x;
        float in = dcOut + clockNoise(s, hz) * gIn1;       // a bypassed section makes no noise
        if (tgtN != curN && fade == 0) { oldN = curN; curN = tgtN; fade = kFade; }
        float d;
        uint32_t stuckBit = s.stuck > 0 ? (s.stuck > .66f ? 1u << 11 : s.stuck > .33f ? 1u << 9 : 1u << 7) : 0u;
        auto rd = [&](int len) { return rep.b[((rep.w - uint32_t(len)) | stuckBit) & rep.mask]; };
        d = rd(curN);
        if (fade > 0)
        {
            const float t = float(fade) / float(kFade);
            d += (rd(oldN) - d) * t;
            --fade;
        }
        float fbk = d;
        if (fbNow < .999f) { loopLp += .72f * (d - loopLp); fbk = loopLp + (d - loopLp) * .35f; }      // each repeat a little darker
        else loopLp = d;
        float wr = soft(in * inGain1 + fbk * fbNow + fbVerb * s.cross * .9f);
        if (std::fabs(wr) < 1e-15f) wr = 0;
        if (s.rot > 0 && (rnd() & 4095u) < uint32_t(s.rot * s.rot * 40.f)) wr = -wr * .7f;
        rep.push(wr);
        // Crush: what goes into the reducer, repeats or input
        const float m = d + (dcOut - d) * crushNow;
        if (holdStep >= .999f) held = m;
        else
        {
            holdAcc += holdStep;
            if (holdAcc >= 1.f) { holdAcc -= 1.f; held = m; }
        }
        float y = held;
        if (s.starve > 0)
        {
            const float st = 1.f + (1.f - s.starve) * (1.f - s.starve) * 60.f + 2.f;
            y = std::floor(y * st + .5f) / st;
        }
        h[0] = y;
        h[1] = y;
    }

    float clockNoise(const Settings& s, float hz)
    {
        float n = 0;
        if (hz < 8000.f && s.noise > 0)
        {
            const float a = (8000.f - hz) / 7000.f;
            n = rndf() * a * std::sqrt(a) * s.noise * .045f;
        }
        if (s.whine > 0)
        {
            whinePh += .21f;
            if (whinePh >= 1.f) whinePh -= 1.f;
            n += (whinePh < .5f ? 1.f : -1.f) * s.whine * s.whine * .06f;
        }
        return n;
    }

    static constexpr int kLine[8] = {1123, 1367, 1619, 1931, 2269, 2657, 3163, 3761};

    void verbTick(const Settings& s, float hz, float x, float* h)
    {
        // octave up: two heads half a window apart read the room's own output
        const float kWin = 2600.f;
        shPos += 1.f / kWin;                  // heads move one tick closer per tick: +12 semitones
        if (shPos >= 1.f) shPos -= 1.f;
        float p2 = shPos + .5f;
        if (p2 >= 1.f) p2 -= 1.f;
        auto head = [&](float p) {
            const float del = 1.f + (1.f - p) * kWin;
            const int i = int(del);
            const float fr = del - float(i);
            const float a = shift.tap(i), b = shift.tap(i + 1);
            const float w = win[int(p * 511.f)];
            return (a + (b - a) * fr) * w * w;
        };
        const float up = head(shPos) + head(p2);
        shimLp += .42f * (up - shimLp);
        shimHp += .03f * (shimLp - shimHp);
        const float shim = soft((shimLp - shimHp) * shimAmt * 1.25f);

        float in = x + clockNoise(s, hz) * .5f * gIn2 + shim;
        const float late = pre.tap(3600);      // 100 ms at 36 kHz
        pre.push(soft(in));
        float v = late;
        static const int kAp[4] = {211, 317, 569, 877};
        for (int i = 0; i < 4; i++)
        {
            const float d = ap[i].tap(kAp[i]);
            const float w = v - .62f * d;
            ap[i].push(w);
            v = d + .62f * w;
        }
        float o[8], sum = 0;
        for (int i = 0; i < 8; i++)
        {
            const float t = fdn[i].tap(kLine[i]);
            damp[i] += .62f * (t - damp[i]);
            o[i] = (damp[i] * .55f + t * .45f) * lineGain[i];
            sum += o[i];
        }
        sum *= .25f;
        const float inj = v * verbIn * .5f;
        for (int i = 0; i < 8; i++)
        {
            float y = o[i] - sum + ((i & 1) ? -inj : inj);
            if (std::fabs(y) < 1e-15f) y = 0;
            fdn[i].push(soft(y));
        }
        const float l = (o[0] - o[2] + o[4] - o[6]) + (o[1] + o[5]) * .5f;
        const float r = (o[1] - o[3] + o[5] - o[7]) + (o[2] + o[6]) * .5f;
        const float m = .5f * (l + r);
        shift.push(toneS.lp(soft(m * .8f)));
        const float fl = tone.lp(.5f * (l + r)) * toneMake;
        const float side = .5f * (l - r);
        h[0] = (fl + side * .7f) * .95f;
        h[1] = (fl - side * .7f) * .95f;
        fbVerb = fl * .5f;
    }
};
constexpr int Engine::kLine[8];

} // namespace mb
