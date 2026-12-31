// Soft starts (5 to 300 ms fades) and drum hits over a held chord, through every program; demos to build/demos/.
#include "common.h"
int main()
{
    mpc::ScopedDenormalsOff dn;
    const int progs = Host().p->numPrograms();
    float softPk = 0, hitPk = 0; int softAt = 0, hitAt = 0; float softMs = 0;
    for (int k = 0; k < progs; k++) {
        for (float ms : {5.f, 20.f, 80.f, 300.f}) {
            Stereo in = sine(110, .25f, 2.f);
            const Stereo b = sine(164.8f, .2f, 2.f);
            for (size_t i = 0; i < in.l.size(); i++) {
                const float t = float(i) / SR - .5f;
                const float g = t < 0 ? 0.f : std::min(1.f, t * 1000.f / ms);
                in.l[i] = in.r[i] = (in.l[i] + b.l[i]) * g;
            }
            Host h; h.program(k);
            const float pk = peak(h.run(in));
            if (pk > softPk) { softPk = pk; softAt = k; softMs = ms; }
        }
        Stereo in = sine(130.8f, .2f, 4.f);
        const Stereo dr = drums(4.f);
        for (size_t i = 0; i < in.l.size(); i++) { in.l[i] += dr.l[i] * .6f; in.r[i] += dr.r[i] * .6f; }
        Host h; h.program(k);
        const Stereo o = h.run(in);
        if (peak(o) > hitPk) { hitPk = peak(o); hitAt = k; }
    }
    std::printf("programs %d; soft starts: highest peak %.3f (program %d, %.0f ms); hits over a held chord: highest peak %.3f (program %d)\n",
                progs, softPk, softAt, softMs, hitPk, hitAt);
    const char* names[3] = {"drums", "808", "guitar"};
    const Stereo src[3] = {drums(6.f), bass808(6.f), guitar(6.f)};
    for (int s = 0; s < 3; s++) { writeWav((std::string("build/demos/dry_") + names[s] + ".wav").c_str(), src[s]); }
    for (int s = 0; s < 3; s++) for (int k : {0, 1, 4, 10, 12, 14, 16, 21, 22, 24, 28}) {
        Host h; h.program(k); h.bpm = 92; h.playing = true;
        Stereo in = src[s]; const Stereo tail = silence(3.f); in.l.insert(in.l.end(), tail.l.begin(), tail.l.end()); in.r.insert(in.r.end(), tail.r.begin(), tail.r.end());
        writeWav((std::string("build/demos/") + names[s] + "_p" + std::to_string(k) + ".wav").c_str(), h.run(in));
    }
    return 0;
}
