// CPU of the worst settings, best of 5, and the memory one instance takes. MIT (c) 2026 GreasyCratez.
#include "common.h"
#include <chrono>
#include <cstdlib>
#include <new>
static size_t gBytes = 0;
void* operator new(size_t n) { gBytes += n; if (void* p = std::malloc(n ? n : 1)) return p; std::abort(); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
void operator delete[](void* p, size_t) noexcept { std::free(p); }
int main()
{
    mpc::ScopedDenormalsOff off;
    const Stereo in = guitar(4.f);
    const size_t before = gBytes; { Host h; std::printf("memory per instance: %.2f MB\n", double(gBytes - before) / 1e6); }
    const float clocks[] = {0, 50, 100};
    for (float c : clocks) for (int k = 0; k < 3; k++) {
        double best = 1e9;
        for (int rep = 0; rep < 5; rep++) {
            Host h; h.set(pClock, c);
            if (k == 0) { h.set(pRepeater, 0); h.set(pAmbience, 0); }
            if (k == 2) { h.set(pSeq, 1); h.set(pRate, 100); h.set(pMode, 10); h.set(pStep, 11); h.set(pFeedback, 100); h.set(pDiffusion, 100); h.set(bBend, 1); for (int i = bJitter; i < bBend; i++) h.set(i, 100); }
            const auto a = std::chrono::steady_clock::now(); h.run(in); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
        }
        std::printf("clock %3.0f %-12s %.2f %% of one PC core\n", c, k == 0 ? "off" : k == 1 ? "defaults" : "everything", best / 4.0 * 100);
    }
}
