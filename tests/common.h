#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// Test host and signals. MIT (c) 2026 GreasyCratez.
#pragma once
#define MOONBITZ_NO_ENTRY
#include "../src/Moonbitz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

typedef std::vector<float> Buf;
struct Stereo { Buf l, r; };
static const float SR = 44100.f;

struct Host {
    std::unique_ptr<Moonbitz> p{new Moonbitz()};
    Host() { p->prepare(SR, 512); p->reset(); }
    double bpm = 0; bool playing = false;
    void set(int i, float v) { p->set(i, v); }
    void program(int i) { p->setProgram(i); }
    // render in blocks; `at` runs before each block with the sample position
    template <class F> Stereo run(const Stereo& in, int block, F at)
    {
        Stereo o{Buf(in.l.size()), Buf(in.l.size())};
        for (size_t s = 0; s < in.l.size(); s += size_t(block)) {
            at(s);
            const int n = int(std::min(size_t(block), in.l.size() - s));
            const float* ins[2] = {in.l.data() + s, in.r.data() + s};
            float* outs[2] = {o.l.data() + s, o.r.data() + s};
            mpc::ProcessContext c; c.inputs = ins; c.outputs = outs; c.numInputs = 2; c.numOutputs = 2; c.numFrames = n; c.sampleRate = SR;
            if (bpm > 0) { c.transport.tempoValid = true; c.transport.ppqValid = playing; c.transport.playing = playing; c.transport.bpm = bpm; c.transport.ppqPos = double(s) / SR * bpm / 60.0; }
            p->process(c);
        }
        return o;
    }
    Stereo run(const Stereo& in, int block = 128) { return run(in, block, [](size_t) {}); }
};

static Stereo mono(const Buf& b) { return {b, b}; }
static Stereo silence(float sec) { return mono(Buf(size_t(sec * SR), 0.f)); }
static Stereo sine(float f, float amp, float sec)
{
    Buf b(size_t(sec * SR));
    for (size_t i = 0; i < b.size(); i++) b[i] = amp * float(std::sin(2 * 3.14159265358979 * f * i / SR));
    return mono(b);
}
// plucked chords: our "guitar"
static Stereo guitar(float sec)
{
    Buf b(size_t(sec * SR), 0.f);
    static const float notes[4][3] = {{110, 165, 220}, {98, 147, 247}, {131, 196, 262}, {87, 175, 220}};
    for (size_t i = 0; i < b.size(); i++) {
        const float t = i / SR; const int bar = int(t / .5f); const float u = t - bar * .5f;
        float v = 0;
        for (int n = 0; n < 3; n++) { const float f = notes[bar % 4][n]; float h = 0; for (int k = 1; k <= 6; k++) h += std::sin(6.2831853f * f * k * u) / k * std::exp(-u * k * 1.3f); v += h; }
        b[i] = .12f * v * std::exp(-u * 3.f) * std::min(1.f, u * 400.f);
    }
    return mono(b);
}
static Stereo drums(float sec)
{
    Buf b(size_t(sec * SR), 0.f); unsigned s = 12345;
    for (size_t i = 0; i < b.size(); i++) {
        const float t = i / SR; const float k = std::fmod(t, .5f), sn = std::fmod(t + .5f, 1.f), h = std::fmod(t, .25f);
        s = s * 1103515245u + 12345u; const float w = float((s >> 9) & 0xffff) / 32768.f - 1.f;
        b[i] = .55f * std::sin(6.2831853f * (50.f * k + 2.5f * (1.f - std::exp(-k * 40.f)))) * std::exp(-k * 14.f) + .3f * w * std::exp(-sn * 30.f) + .12f * w * std::exp(-h * 90.f);
    }
    return mono(b);
}
static Stereo bass808(float sec)
{
    Buf b(size_t(sec * SR), 0.f); static const float f[4] = {41.2f, 49.f, 55.f, 36.7f};
    for (size_t i = 0; i < b.size(); i++) {
        const float t = i / SR; const int n = int(t / .75f); const float u = t - n * .75f;
        b[i] = .5f * std::sin(6.2831853f * f[n % 4] * u) * std::exp(-u * 2.2f) * std::min(1.f, u * 500.f);
    }
    return mono(b);
}
// loudness: K-weighted-like (one high shelf + 60 Hz high pass), dB
static double loud(const Stereo& s, size_t from, size_t to)
{
    double e = 0; int cnt = 0;
    const Buf* ch[2] = {&s.l, &s.r};
    for (int c = 0; c < 2; c++) {
        double hp = 0, px = 0, lp = 0;
        for (size_t i = 0; i < to && i < ch[c]->size(); i++) {
            const double x = (*ch[c])[i];
            hp = .9915 * (hp + x - px); px = x;
            lp += .2 * (hp - lp);
            const double y = hp + .58 * (hp - lp);
            if (i >= from) { e += y * y; cnt++; }
        }
    }
    return 10 * std::log10(e / std::max(1, cnt) + 1e-20);
}
static float clampf2(float v) { return std::max(-.95f, std::min(.95f, v)); }
static float peak(const Stereo& s, size_t from = 0) { float p = 0; for (size_t i = from; i < s.l.size(); i++) p = std::max(p, std::max(std::fabs(s.l[i]), std::fabs(s.r[i]))); return p; }
static bool finite(const Stereo& s) { for (size_t i = 0; i < s.l.size(); i++) if (!std::isfinite(s.l[i]) || !std::isfinite(s.r[i])) return false; return true; }
static void writeWav(const char* path, const Stereo& s)
{
    FILE* f = std::fopen(path, "wb"); if (!f) return;
    const uint32_t n = uint32_t(s.l.size()), bytes = n * 4, sr = 44100, br = sr * 4; uint32_t u; uint16_t h;
    std::fwrite("RIFF", 1, 4, f); u = 36 + bytes; std::fwrite(&u, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); u = 16; std::fwrite(&u, 4, 1, f);
    h = 1; std::fwrite(&h, 2, 1, f); h = 2; std::fwrite(&h, 2, 1, f); std::fwrite(&sr, 4, 1, f); std::fwrite(&br, 4, 1, f); h = 4; std::fwrite(&h, 2, 1, f); h = 16; std::fwrite(&h, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f);
    for (uint32_t i = 0; i < n; i++) for (float v : {s.l[i], s.r[i]}) { const int16_t q = int16_t(std::max(-1.f, std::min(1.f, v)) * 32767); std::fwrite(&q, 2, 1, f); }
    std::fclose(f);
}
