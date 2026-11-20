// MPC Vocoder & Carrier Send — CPU Benchmark (44.1 kHz, 128-frame = 2902.5 us budget).
#include "../dsp/CarrierLink.h"
#include "../dsp/VocoderEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mpcvoc;

static void benchVoc (const char* label, int bands, int source, int carMode, bool chorus)
{
    const float sr = 44100.0f;
    const int blk = 128;
    VocoderEngine eng;
    eng.prepare (sr);
    VocoderParams p;
    p.numBands = bands;
    p.source = source;
    p.carMode = carMode;
    p.ensemble = chorus ? 0.5f : 0.0f;
    p.sibilance = 0.6f;

    std::vector<float> mod (blk), car (blk), outL (blk), outR (blk);
    for (int i = 0; i < blk; ++i)
    {
        mod[(size_t) i] = 0.4f * std::sin (kTwoPi * 300.0f * i / sr);
        car[(size_t) i] = 0.4f * std::sin (kTwoPi * 110.0f * i / sr);
    }

    for (int b = 0; b < 40; ++b)
        eng.process (mod.data(), mod.data(), car.data(), car.data(), outL.data(), outR.data(), blk, p);

    std::vector<double> us;
    us.reserve (500);
    for (int b = 0; b < 500; ++b)
    {
        const auto t0 = std::chrono::steady_clock::now();
        eng.process (mod.data(), mod.data(), car.data(), car.data(), outL.data(), outR.data(), blk, p);
        const auto t1 = std::chrono::steady_clock::now();
        us.push_back (std::chrono::duration<double, std::micro> (t1 - t0).count());
    }
    double sum = 0.0;
    for (double x : us) sum += x;
    std::sort (us.begin(), us.end());
    const double avg = sum / (double) us.size();
    const double p99 = us[(size_t) (us.size() * 99 / 100)];
    const double budget = (128.0 / sr) * 1e6;
    std::printf ("%-38s %8.1f %8.1f %7.2f%% %7.2f%%\n",
                 label, avg, p99, (avg / budget) * 100.0, (p99 / budget) * 100.0);
}

int main()
{
    std::printf ("=== MPC Vocoder CPU Benchmark (44.1 kHz, 128-frame = 2902.5 us) ===\n");
    std::printf ("%-38s %8s %8s %8s %8s\n", "Scenario", "Avg(us)", "p99(us)", "Avg%128", "p99%128");
    std::printf ("----------------------------------------------------------------------------\n");
    benchVoc ("Vocoder 8-Band Ext (no chorus)",       8,  0, 1, false);
    benchVoc ("Vocoder 12-Band Ext + Chorus",        12,  0, 1, true);
    benchVoc ("Vocoder 16-Band Ext + Chorus",        16,  0, 1, true);
    benchVoc ("Vocoder 20-Band Ext + Chorus",        20,  0, 1, true);
    benchVoc ("Vocoder 16-Band Int VP-Strings + FX", 16,  1, 1, true);
    benchVoc ("Vocoder 16-Band Int Chord Min9 + FX", 16,  1, 3, true);
    benchVoc ("Vocoder 20-Band Both + Chord + FX",   20,  2, 3, true);
    return 0;
}
