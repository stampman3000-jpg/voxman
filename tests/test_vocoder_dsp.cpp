// MPC Vocoder — DSP Tonal Selectivity, Loudness, Sibilance, Internal Carrier & Sidechain Link Test Suite.
#include "../dsp/CarrierLink.h"
#include "../dsp/VocoderEngine.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace mpcvoc;

static int gPass = 0, gFail = 0;

static void check (bool ok, const char* name, const char* detail = "")
{
    if (ok) { ++gPass; std::printf ("PASS  %-48s %s\n", name, detail); }
    else    { ++gFail; std::printf ("FAIL  %-48s %s\n", name, detail); }
}

// Compute Goertzel narrowband RMS energy in a frequency bin (Hz).
static double bandEnergy (const std::vector<float>& x, int start, float sr, float fLo, float fHi)
{
    // Sum energy across 5 probe tones inside [fLo, fHi]
    double acc = 0.0;
    const int N = (int) x.size() - start;
    for (int k = 0; k < 5; ++k)
    {
        const float hz = fLo + (fHi - fLo) * (float) k / 4.0f;
        double re = 0.0, im = 0.0;
        const double w = 2.0 * 3.14159265358979323846 * (double) hz / (double) sr;
        for (int i = 0; i < N; ++i)
        {
            const double s = x[(size_t) (start + i)];
            re += s * std::cos (w * i);
            im += s * std::sin (w * i);
        }
        acc += (re * re + im * im) / ((double) N * (double) N);
    }
    return std::sqrt (acc);
}

static double rmsOf (const std::vector<float>& x, int start = 0)
{
    double s = 0.0;
    const int n = (int) x.size() - start;
    for (int i = start; i < (int) x.size(); ++i) s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (s / std::max (1, n));
}

static bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}

int main()
{
    const float sr = 44100.0f;
    const int N = 22050; // 0.5 s
    char msg[160];

    std::printf ("=== MPC Vocoder DSP & Sidechain Validation Suite (sr=%.0f Hz) ===\n\n", sr);

    // Build a bright 110 Hz sawtooth carrier (-12 dBFS RMS)
    std::vector<float> sawCar (N);
    {
        float ph = 0.0f;
        const float dt = 110.0f / sr;
        for (int i = 0; i < N; ++i)
        {
            sawCar[(size_t) i] = (2.0f * ph - 1.0f) * 0.42f;
            ph += dt; if (ph >= 1.0f) ph -= 1.0f;
        }
    }

    // 1. Tonal Formant Selectivity Test (proves true tonal vowel carving, NOT broadband amplitude modulation!)
    {
        std::vector<float> modLow (N), modHi (N);
        for (int i = 0; i < N; ++i)
        {
            modLow[(size_t) i] = 0.35f * std::sin (kTwoPi * 330.0f  * i / sr);  // Low vowel formant (F1)
            modHi [(size_t) i] = 0.35f * std::sin (kTwoPi * 2640.0f * i / sr);  // High vowel formant (F3)
        }

        VocoderEngine eng1, eng2;
        eng1.prepare (sr); eng2.prepare (sr);
        VocoderParams p;
        p.source = 0; p.numBands = 16; p.wet = 1.0f; p.sibilance = 0.0f; p.ensemble = 0.0f; p.focus = 0.60f;

        std::vector<float> outLowL (N), outLowR (N), outHiL (N), outHiR (N);
        for (int pos = 0; pos < N; pos += 128)
        {
            const int n = std::min (128, N - pos);
            eng1.process (modLow.data() + pos, modLow.data() + pos, sawCar.data() + pos, sawCar.data() + pos,
                          outLowL.data() + pos, outLowR.data() + pos, n, p);
            eng2.process (modHi.data() + pos,  modHi.data() + pos,  sawCar.data() + pos, sawCar.data() + pos,
                          outHiL.data() + pos,  outHiR.data() + pos,  n, p);
        }

        // Measure 330 Hz harmonic energy vs 2640 Hz harmonic energy in both outputs
        const double lowMod_eLow = bandEnergy (outLowL, N / 2, sr, 280.0f, 380.0f);
        const double lowMod_eHi  = bandEnergy (outLowL, N / 2, sr, 2400.0f, 2900.0f);
        const double hiMod_eLow  = bandEnergy (outHiL,  N / 2, sr, 280.0f, 380.0f);
        const double hiMod_eHi   = bandEnergy (outHiL,  N / 2, sr, 2400.0f, 2900.0f);

        const double sepLowDb = 20.0 * std::log10 ((lowMod_eLow + 1e-9) / (lowMod_eHi + 1e-9));
        const double sepHiDb  = 20.0 * std::log10 ((hiMod_eHi  + 1e-9) / (hiMod_eLow + 1e-9));
        std::snprintf (msg, sizeof (msg), "F1_sep=%.1f dB, F3_sep=%.1f dB (target >20 dB)", sepLowDb, sepHiDb);
        check (sepLowDb > 20.0 && sepHiDb > 20.0 && allFinite (outLowL) && allFinite (outHiL),
               "4-pole tonal formant selectivity (not tremolo)", msg);

        // 2. Output loudness & gain staging (must be hot & clear, not quiet -24 dBFS!)
        const double rmsDbLow = 20.0 * std::log10 (rmsOf (outLowL, N / 2) + 1e-9);
        const double rmsDbHi  = 20.0 * std::log10 (rmsOf (outHiL,  N / 2) + 1e-9);
        std::snprintf (msg, sizeof (msg), "F1_out=%.1f dBFS, F3_out=%.1f dBFS", rmsDbLow, rmsDbHi);
        check (rmsDbLow > -16.0 && rmsDbHi > -16.0, "Hot mix-ready output loudness (>-16 dBFS)", msg);
    }

    // 3. Unvoiced Sibilance Consonant Clarity Test
    {
        FastRng rng;
        OnePole hp; hp.setCutoff (4500.0f, sr);
        std::vector<float> consMod (N);
        for (int i = 0; i < N; ++i) consMod[(size_t) i] = hp.hp (rng.nextBipolar()) * 0.45f;

        VocoderEngine eOff, eOn;
        eOff.prepare (sr); eOn.prepare (sr);
        VocoderParams pOff, pOn;
        pOff.source = 0; pOff.sibilance = 0.0f; pOff.ensemble = 0.0f;
        pOn = pOff; pOn.sibilance = 0.85f;

        std::vector<float> oOffL (N), oOffR (N), oOnL (N), oOnR (N);
        eOff.process (consMod.data(), consMod.data(), sawCar.data(), sawCar.data(), oOffL.data(), oOffR.data(), N, pOff);
        eOn.process  (consMod.data(), consMod.data(), sawCar.data(), sawCar.data(), oOnL.data(),  oOnR.data(),  N, pOn);
        const double rOff = rmsOf (oOffL, N / 2), rOn = rmsOf (oOnL, N / 2);
        std::snprintf (msg, sizeof (msg), "sibOff=%.3f -> sibOn=%.3f", rOff, rOn);
        check (rOn > rOff * 1.4 && allFinite (oOnL), "Unvoiced sibilance consonant clarity boost", msg);
    }

    // 4. Formant Shift Test (+7 st shifts carrier synthesis bands upward)
    {
        std::vector<float> mod (N);
        for (int i = 0; i < N; ++i) mod[(size_t) i] = 0.35f * std::sin (kTwoPi * 660.0f * i / sr);

        VocoderEngine e0, eUp;
        e0.prepare (sr); eUp.prepare (sr);
        VocoderParams p0, pUp;
        p0.source = 0; p0.sibilance = 0.0f; p0.ensemble = 0.0f; p0.formantSt = 0.0f;
        pUp = p0; pUp.formantSt = 7.0f; // +7 semitones (~1.5x -> ~990 Hz!)

        std::vector<float> y0L (N), y0R (N), yUpL (N), yUpR (N);
        e0.process  (mod.data(), mod.data(), sawCar.data(), sawCar.data(), y0L.data(),  y0R.data(),  N, p0);
        eUp.process (mod.data(), mod.data(), sawCar.data(), sawCar.data(), yUpL.data(), yUpR.data(), N, pUp);

        const double eUpHi = bandEnergy (yUpL, N / 2, sr, 900.0f, 1100.0f);
        const double e0Hi  = bandEnergy (y0L,  N / 2, sr, 900.0f, 1100.0f);
        std::snprintf (msg, sizeof (msg), "1kHz energy: 0st=%.4f -> +7st=%.4f", e0Hi, eUpHi);
        check (eUpHi > e0Hi * 2.5, "Formant shift moves spectral peak cleanly", msg);
    }

    // 5. All 5 Internal Carrier Modes + Ensemble Chorus + Stereo Spread + Live Band Meters
    {
        std::vector<float> vocalMod (N);
        for (int i = 0; i < N; ++i)
            vocalMod[(size_t) i] = 0.30f * std::sin (kTwoPi * 220.0f * i / sr)
                                 + 0.25f * std::sin (kTwoPi * 1100.0f * i / sr);

        bool allModesOk = true;
        for (int cm = 0; cm < 5; ++cm)
        {
            VocoderEngine eng;
            eng.prepare (sr);
            VocoderParams p;
            p.source = 1; p.carMode = cm; p.ensemble = 0.5f; p.stereo = 0.6f;
            std::vector<float> oL (N), oR (N);
            for (int pos = 0; pos < N; pos += 128)
            {
                const int n = std::min (128, N - pos);
                eng.process (vocalMod.data() + pos, vocalMod.data() + pos, nullptr, nullptr,
                             oL.data() + pos, oR.data() + pos, n, p);
            }
            const double rms = rmsOf (oL, N / 2);
            double maxMeter = 0.0;
            for (int m = 0; m < kMeterCols; ++m) maxMeter = std::max (maxMeter, (double) eng.meterLevel (m));
            if (! allFinite (oL) || ! allFinite (oR) || rms < 0.08 || maxMeter < 0.2) allModesOk = false;
        }
        check (allModesOk, "All 5 Internal Carrier modes + Chorus + Meters");
    }

    // 6. Lock-Free CarrierLink Ring Buffer: Play + Loop Wraparound + Stopped Live Audition!
    {
        CarrierShm shm {};
        shm.magic.store (kCarrierMagic);
        shm.version.store (kCarrierVersion);
        CarrierWriter w; w.init (&shm);
        CarrierReader r; r.init (&shm);

        std::vector<float> txL (128, 0.5f), txR (128, -0.5f), rxL (128), rxR (128);

        // 6a. Playing steadily (samplePos advancing 0, 128, 256, 384)
        bool playOk = true;
        for (int blk = 0; blk < 6; ++blk)
        {
            w.publish (1, txL.data(), txR.data(), 128, (double) (blk * 128), true, true);
            const bool got = r.read (1, rxL.data(), rxR.data(), 128, (double) (blk * 128), true, true);
            if (blk >= 1 && (! got || std::fabs (rxL[0] - 0.5f) > 1e-6f)) playOk = false;
        }
        check (playOk && r.linkState() == LinkState::Locked, "CarrierLink exact 1-block lock while playing");

        // 6b. Loop wraparound (samplePos jumps from 640 back to 0!) — ZERO dropouts!
        w.publish (1, txL.data(), txR.data(), 128, 0.0, true, true);
        const bool loopGot = r.read (1, rxL.data(), rxR.data(), 128, 0.0, true, true);
        check (loopGot && std::fabs (rxL[0] - 0.5f) < 1e-6f, "CarrierLink seamless on bar loop wraparound");

        // 6c. Transport STOPPED (samplePos frozen at 0.0, playing=false) — LIVE auditioning works!
        bool stopOk = true;
        for (int blk = 0; blk < 5; ++blk)
        {
            std::fill (txL.begin(), txL.end(), 0.25f + 0.05f * blk);
            w.publish (1, txL.data(), txR.data(), 128, 0.0, true, false);
            const bool got = r.read (1, rxL.data(), rxR.data(), 128, 0.0, true, false);
            if (! got || rxL[0] < 0.20f) stopOk = false;
        }
        check (stopOk && r.linkState() == LinkState::Live, "CarrierLink live auditioning when transport stopped");

        // 6d. Unmatched bus (Bus 3 has no sender) -> cleanly returns false + silence!
        const bool wrongBus = r.read (3, rxL.data(), rxR.data(), 128, 0.0, true, false);
        check (! wrongBus && r.linkState() == LinkState::NoSend && rxL[0] == 0.0f, "CarrierLink silent on inactive bus");
    }

    std::printf ("\nSummary: %d passed, %d failed\n", gPass, gFail);
    return gFail == 0 ? 0 : 1;
}
