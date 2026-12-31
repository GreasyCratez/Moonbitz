// Moonbitz - a repeater and an octave-shimmer room that run on one bendable clock, with a step sequencer that
// jumps the clock in musical intervals. The sound is made in mb_engine.h (signal flow there); this file is the
// front panel: parameters, read-outs and programs.
//
// SPDX-License-Identifier: MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "mb_engine.h"

#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {
// Order and ids are permanent once released.
enum P {
    pOutput, pStep, pMode, pRate, pClock, pCrush, pSRate, pRLevel, pTime, pFeedback, pVLevel, pDiffusion, pFilter,
    pSeq, pRepeater, pAmbience, pTap, pKillRep, pKillAmb, pSeqClock, pDivision, pStepKey, pMoves, pGlide, pWidth, pNoise, pTails,
    bJitter, bStuck, bRot, bWhine, bCross, bStarve, bSlip, bBend, kCount
};
}

class Moonbitz : public mpc::Plugin {
    mb::Engine engine;
public:
    static mpc::PluginInfo info()
    {
        mpc::PluginInfo i;
        i.name = "Moonbitz"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('M', 'b', 'i', 't');   // == "uid" in plugin.json
        i.version = 1000; i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.sendsMidi = false; i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    Moonbitz() : mpc::Plugin(info())
    {
        auto knob = [&](const char* id, const char* name, float def) { addParam(mpc::floatParam(id, name, 0, 100, def, "", 1)); };
        auto pct = [&](const char* id, const char* name, int def) { addParam(mpc::intParam(id, name, 0, 100, def, "")); };
        auto key = [&](const char* id, const char* name, bool def) { addParam(mpc::boolParam(id, name, def)); };
        addParam(mpc::floatParam("output", "Volume", -24, 12, 0, "", 1));
        addParam(mpc::choiceParam("step", "Step Size", {"tiny", "m2", "M2", "m3", "M3", "P4", "P5", "m6", "M6", "m7", "M7", "oct"}, 6));
        addParam(mpc::choiceParam("mode", "Mode", {"Up 2", "Up 3", "Up 4", "Up Max", "Down 2", "Down 3", "Down 4", "Down Min", "Up-Down", "Up-Dn Max", "Random"}, 2));
        knob("rate", "Rate", 45);
        knob("clock", "Clock", 50);
        pct("crush", "Crush", 15);
        pct("srate", "Sample Rate", 20);
        pct("rlevel", "Repeat Level", 40);
        knob("time", "Time", 72);
        pct("feedback", "Feedback", 45);
        pct("vlevel", "Reverb Level", 42);
        pct("diffusion", "Diffusion", 55);
        pct("filter", "Filter", 72);
        key("seq", "Sequencer", false);
        key("repeater", "Repeater", true);
        key("ambience", "Ambience", true);
        key("tap", "Tap", false);
        key("kill_rep", "Kill Dry Rep", false);
        key("kill_amb", "Kill Dry Amb", false);
        addParam(mpc::choiceParam("seq_clock", "Seq Clock", {"Rate", "Tempo", "Manual"}, 0));
        addParam(mpc::choiceParam("division", "Division", {"1/1", "1/2", "1/4", "1/8 dot", "1/8", "1/8 trip", "1/16", "1/16 trip", "1/32", "1/64"}, 4));
        key("step_key", "Step", false);
        addParam(mpc::choiceParam("moves", "Clock Moves", {"Both", "Repeater", "Ambience"}, 0));
        pct("glide", "Step Glide", 0);
        pct("width", "Width", 0);
        pct("noise", "Clock Noise", 50);
        key("tails", "Tails", true);
        pct("b_jitter", "Jitter", 0);
        pct("b_stuck", "Stuck", 0);
        pct("b_rot", "Rot", 0);
        pct("b_whine", "Whine", 0);
        pct("b_cross", "Cross", 0);
        pct("b_starve", "Starve", 0);
        pct("b_slip", "Slip", 0);
        key("b_bend", "Bend", false);
        programs();
    }

    void prepare(double rate, int) override { engine.prepare(rate > 0 ? float(rate) : 44100.f); }
    void reset() override { engine.reset(); }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[40];
        const int n = int(std::floor(v + .5f));
        switch (i)
        {
        case pOutput: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pRate:
        {
            const double t = mb::stepSeconds(v * .01f);
            if (t >= 1.0) std::snprintf(s, sizeof s, "%.2f s", t);
            else std::snprintf(s, sizeof s, t >= .1 ? "%.0f ms" : "%.1f ms", t * 1000.0);
            break;
        }
        case pClock:
        {
            const double k = mb::clockHz(v * .01f) * .001;
            std::snprintf(s, sizeof s, k < 10 ? "%.2f kHz" : "%.1f kHz", k);
            break;
        }
        case pCrush: if (n <= 0) std::snprintf(s, sizeof s, "Delay"); else if (n >= 100) std::snprintf(s, sizeof s, "Dry"); else std::snprintf(s, sizeof s, "Dry %d %%", n); break;
        case pFeedback: if (n >= 99) std::snprintf(s, sizeof s, "Infinite"); else std::snprintf(s, sizeof s, "%d %%", n); break;
        case pTime: case pSRate: case pRLevel: case pVLevel: case pDiffusion: case pFilter: case pGlide: case pWidth: case pNoise:
            std::snprintf(s, sizeof s, "%d %%", n); break;
        default:
            if (i >= bJitter && i < bBend) { if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%d %%", n); break; }
            return false;
        }
        out = s;
        return true;
    }

    mb::Settings settings() const
    {
        auto U = [&](int i) { return get(i) * .01f; };
        mb::Settings s;
        s.outGain = std::fabs(get(pOutput)) < .02f ? 1.f : std::pow(10.f, get(pOutput) * .05f);
        s.step = getInt(pStep); s.mode = getInt(pMode); s.run = getInt(pSeqClock); s.division = getInt(pDivision); s.moves = getInt(pMoves);
        s.rate = U(pRate); s.clock = U(pClock); s.crush = U(pCrush); s.srate = U(pSRate); s.rlevel = U(pRLevel);
        s.time = U(pTime); s.fb = U(pFeedback); s.vlevel = U(pVLevel); s.diff = U(pDiffusion); s.filter = U(pFilter);
        s.glide = U(pGlide); s.width = U(pWidth); s.noise = U(pNoise);
        s.seq = getBool(pSeq); s.repeater = getBool(pRepeater); s.ambience = getBool(pAmbience);
        s.killRep = getBool(pKillRep); s.killAmb = getBool(pKillAmb); s.tails = getBool(pTails);
        s.tap = getBool(pTap); s.stepKey = getBool(pStepKey);
        if (getBool(bBend))
        {
            s.jitter = U(bJitter); s.stuck = U(bStuck); s.rot = U(bRot); s.whine = U(bWhine);
            s.cross = U(bCross); s.starve = U(bStarve); s.slip = U(bSlip);
        }
        return s;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numInputs < 1 || ctx.numOutputs < 1 || !ctx.inputs || !ctx.outputs) return;
        mb::Settings s = settings();
        s.tempoValid = ctx.transport.tempoValid;
        s.ppqValid = ctx.transport.ppqValid;
        s.playing = ctx.transport.playing;
        s.bpm = ctx.transport.bpm;
        s.ppq = ctx.transport.ppqPos;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 && ctx.inputs[1] ? ctx.inputs[1] : inL;
        if (ctx.numOutputs > 1 && ctx.outputs[1]) engine.process(s, inL, inR, ctx.outputs[0], ctx.outputs[1], n);
        else
        {
            float spare[64];
            for (int at = 0; at < n; at += 64) engine.process(s, inL + at, inR + at, ctx.outputs[0] + at, spare, std::min(64, n - at));
        }
    }

    mb::Engine& core() { return engine; }      // for the tests

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v((size_t)numParams(), 0.f);
        for (int i = 0; i < numParams(); i++) v[(size_t)i] = param(i).def;
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        enum { tiny, m2, M2, m3, M3, P4, P5, m6, M6, m7, M7, oct };
        enum { Up2, Up3, Up4, UpMax, Dn2, Dn3, Dn4, DnMin, UpDn, UpDnMax, Rnd };
        enum { d1, d2, d4, d8d, d8, d8t, d16, d16t, d32, d64 };
        const int Tempo = mb::kTempoRun;
        prog("Init", {});
        // repeats
        prog("Delay: Tape Moon", {{pOutput, -1.5f}, {pCrush, 0}, {pSRate, 0}, {pTime, 76}, {pFeedback, 52}, {pRLevel, 55}, {pVLevel, 18}, {pClock, 50}});
        prog("Delay: Small Slap", {{pOutput, -1.5f}, {pCrush, 0}, {pSRate, 8}, {pTime, 42}, {pFeedback, 18}, {pRLevel, 62}, {pVLevel, 22}, {pDiffusion, 30}});
        prog("Delay: Long Orbit", {{pOutput, -1.4f}, {pClock, 22}, {pTime, 80}, {pFeedback, 64}, {pRLevel, 52}, {pVLevel, 30}, {pCrush, 5}, {pSRate, 0}});
        prog("Delay: Crushed Repeats", {{pOutput, -1.0f}, {pSRate, 58}, {pCrush, 10}, {pTime, 68}, {pFeedback, 60}, {pRLevel, 55}, {pVLevel, 20}});
        prog("Delay: Half Speed", {{pOutput, -2.5f}, {pClock, 17}, {pTime, 62}, {pFeedback, 55}, {pSRate, 12}, {pRLevel, 44}, {pVLevel, 35}});
        prog("Delay: Bright Ticks", {{pOutput, -3.2f}, {pClock, 80}, {pTime, 48}, {pFeedback, 66}, {pRLevel, 42}, {pSRate, 30}, {pVLevel, 25}});
        // loops
        prog("Loop: Micro Hum", {{pTime, 8}, {pFeedback, 96}, {pRLevel, 40}, {pSRate, 10}, {pVLevel, 40}, {pDiffusion, 60}});
        prog("Loop: Stutter Box", {{pOutput, -3.0f}, {pTime, 34}, {pFeedback, 92}, {pRLevel, 55}, {pCrush, 0}, {pSRate, 25}, {pVLevel, 15}});
        prog("Loop: Frozen Bar", {{pOutput, -0.5f}, {pTime, 88}, {pFeedback, 100}, {pRLevel, 42}, {pSRate, 0}, {pCrush, 0}, {pVLevel, 25}});
        // crush
        prog("Crush: Parallel Grit", {{pOutput, -1.5f}, {pCrush, 100}, {pSRate, 45}, {pRLevel, 40}, {pVLevel, 15}, {pDiffusion, 30}});
        prog("Crush: Pocket Radio", {{pOutput, 5.5f}, {pCrush, 100}, {pSRate, 68}, {pClock, 30}, {pRLevel, 48}, {pKillRep, 1}, {pVLevel, 20}, {pDiffusion, 35}});
        prog("Crush: Low Clock Dirt", {{pOutput, -1.0f}, {pClock, 6}, {pCrush, 50}, {pTime, 20}, {pFeedback, 35}, {pRLevel, 50}, {pNoise, 60}, {pVLevel, 20}});
        prog("Crush: Half And Half", {{pOutput, -1.0f}, {pCrush, 50}, {pSRate, 36}, {pTime, 55}, {pFeedback, 48}, {pRLevel, 46}});
        // ambience
        prog("Sky: Cathedral", {{pRepeater, 0}, {pDiffusion, 72}, {pVLevel, 58}, {pFilter, 80}});
        prog("Sky: Glass Halo", {{pRepeater, 0}, {pDiffusion, 85}, {pVLevel, 55}, {pFilter, 100}, {pClock, 56}, {pWidth, 60}});
        prog("Sky: Night Pad", {{pDiffusion, 92}, {pVLevel, 55}, {pFilter, 35}, {pRLevel, 25}, {pClock, 30}});
        prog("Sky: Endless", {{pRepeater, 0}, {pDiffusion, 100}, {pVLevel, 50}, {pFilter, 57}, {pKillAmb, 0}, {pWidth, 50}});
        prog("Sky: Resonant Spot", {{pRepeater, 0}, {pDiffusion, 80}, {pVLevel, 52}, {pFilter, 35}});
        prog("Sky: Wet Only Wash", {{pOutput, 7.0f}, {pDiffusion, 82}, {pVLevel, 68}, {pFilter, 70}, {pKillAmb, 1}, {pRLevel, 40}, {pWidth, 40}});
        prog("Sky: Under Water", {{pClock, 12}, {pDiffusion, 68}, {pVLevel, 55}, {pFilter, 45}, {pRLevel, 30}});
        // sequencer
        prog("Seq: Rising Fifths", {{pOutput, -0.5f}, {pSeq, 1}, {pStep, P5}, {pMode, Up4}, {pSeqClock, Tempo}, {pDivision, d8}, {pClock, 34}, {pFeedback, 55}, {pTime, 62}});
        prog("Seq: Octave Bounce", {{pOutput, -1.5f}, {pSeq, 1}, {pStep, oct}, {pMode, Up2}, {pSeqClock, Tempo}, {pDivision, d8}, {pClock, 45}, {pFeedback, 50}, {pTime, 60}});
        prog("Seq: Falling Thirds", {{pOutput, -1.0f}, {pSeq, 1}, {pStep, M3}, {pMode, Dn3}, {pSeqClock, Tempo}, {pDivision, d8t}, {pClock, 62}, {pFeedback, 58}, {pTime, 65}});
        prog("Seq: Seasick Chorus", {{pOutput, -2.0f}, {pSeq, 1}, {pStep, tiny}, {pMode, UpDn}, {pRate, 68}, {pGlide, 80}, {pCrush, 0}, {pSRate, 0}, {pTime, 30}, {pFeedback, 25}, {pRLevel, 60}, {pMoves, mb::kRepOnly}});
        prog("Seq: Climb The Sky", {{pOutput, -0.5f}, {pSeq, 1}, {pStep, M2}, {pMode, UpMax}, {pSeqClock, Tempo}, {pDivision, d16}, {pClock, 25}, {pDiffusion, 75}, {pVLevel, 50}});
        prog("Seq: Sinking", {{pOutput, -0.5f}, {pSeq, 1}, {pStep, m3}, {pMode, DnMin}, {pSeqClock, Tempo}, {pDivision, d8}, {pClock, 70}, {pDiffusion, 68}, {pFeedback, 55}});
        prog("Seq: Up And Over", {{pSeq, 1}, {pStep, P4}, {pMode, UpDnMax}, {pSeqClock, Tempo}, {pDivision, d16}, {pClock, 30}, {pSRate, 28}, {pFeedback, 52}});
        prog("Seq: Dice Arp", {{pOutput, -1.0f}, {pSeq, 1}, {pStep, oct}, {pMode, Rnd}, {pSeqClock, Tempo}, {pDivision, d16}, {pClock, 45}, {pSRate, 30}, {pFeedback, 60}, {pTime, 55}});
        prog("Seq: Ring Robot", {{pOutput, -1.0f}, {pSeq, 1}, {pStep, oct}, {pMode, Up3}, {pRate, 100}, {pClock, 30}, {pFeedback, 30}, {pTime, 30}, {pRLevel, 48}, {pVLevel, 15}});
        prog("Seq: Slow Harmony", {{pOutput, -1.0f}, {pSeq, 1}, {pStep, P5}, {pMode, Up2}, {pSeqClock, Tempo}, {pDivision, d2}, {pClock, 36}, {pDiffusion, 70}, {pVLevel, 52}, {pTime, 80}, {pGlide, 20}});
        prog("Seq: Step By Hand", {{pOutput, -2.7f}, {pSeq, 1}, {pStep, P4}, {pMode, Up4}, {pSeqClock, mb::kManualRun}, {pClock, 35}, {pFeedback, 78}, {pTime, 58}});
        // drums
        prog("Drums: Snare Room", {{pRepeater, 0}, {pDiffusion, 36}, {pVLevel, 55}, {pFilter, 85}, {pClock, 55}, {pWidth, 50}});
        prog("Drums: Dub Throw", {{pOutput, -0.5f}, {pSeqClock, Tempo}, {pTime, 82}, {pFeedback, 66}, {pSRate, 26}, {pRLevel, 46}, {pVLevel, 25}, {pFilter, 45}});
        prog("Drums: Sampler Grime", {{pOutput, 1.5f}, {pCrush, 100}, {pSRate, 38}, {pClock, 36}, {pKillRep, 1}, {pRLevel, 62}, {pVLevel, 14}, {pDiffusion, 25}});
        // bent
        prog("Bent: Loose Crystal", {{pOutput, -1.0f}, {bBend, 1}, {bJitter, 70}, {pFeedback, 58}});
        prog("Bent: Stuck Address", {{pOutput, -1.0f}, {bBend, 1}, {bStuck, 80}, {pFeedback, 70}, {pTime, 55}});
        prog("Bent: Rotten Bits", {{pOutput, -2.0f}, {bBend, 1}, {bRot, 70}, {bStarve, 35}, {pFeedback, 78}, {pTime, 60}});
        prog("Bent: Clock Bleed", {{pOutput, -0.5f}, {bBend, 1}, {bWhine, 45}, {pClock, 9}, {pSRate, 20}, {pDiffusion, 70}});
        prog("Bent: Crossed Wires", {{pOutput, -1.0f}, {bBend, 1}, {bCross, 55}, {pFeedback, 55}, {pDiffusion, 65}, {pTime, 58}});
        prog("Bent: Slipped Steps", {{pOutput, -1.0f}, {bBend, 1}, {bSlip, 70}, {pSeq, 1}, {pStep, P4}, {pMode, Up4}, {pRate, 55}, {pFeedback, 55}});
    }
};
#ifndef MOONBITZ_NO_ENTRY
GC_PLUGIN_ENTRY(Moonbitz)
#endif
