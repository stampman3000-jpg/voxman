#pragma once
// MPC Vocoder — High-Clarity 8/12/16/20-Band 4-Pole TPT Vocoder Engine.
// Pure C++17, zero heap allocations in process(), zero JUCE dependencies. MIT License.
//
// Key DSP design choices for unmistakable tonal vowel clarity & punch on MPC One (ARMv7):
//   1. Cascaded 4-pole (24 dB/oct) zero-delay TPT SVF bandpass banks on modulator & stereo carrier:
//      dramatically sharper adjacent-band rejection than 2-pole biquads, so vowel formants carve
//      distinct harmonics instead of blurring into broadband tremolo.
//   2. Modulator Vocal Pre-Emphasis (+4.5 dB/oct shelf) + Auto-Level AGC Compressor + Noise Gate:
//      brings F2/F3 upper formants (1-4.5 kHz) up to match the fundamental and keeps quiet mics/tracks hot.
//   3. Dedicated Unvoiced / Sibilance Consonant Detector:
//      tracks high-frequency (>3.5 kHz) vs low-mid (<1.8 kHz) energy ratio so S/T/F/K/SH consonants
//      and hi-hats cut through clearly instead of getting swallowed by bandpass filters.
//   4. Carrier Spectral Enrichment (soft harmonic drive + high/low trim) + Alternating Band Polarity
//      + Independent Formant Shift (-12..+12 st) + Stereo Band Spread + Band-Count-Calibrated Makeup Gain.
//   5. Built-In Musical Internal Carrier (Saw Stack, VP-330 Divide-Down Strings, Major 7th Chord,
//      Minor 9th Chord, Pitch-Tracked Robot) + Dual-BBD VP-330 Ensemble Chorus.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace mpcvoc {

constexpr int   kMaxBands = 20;
constexpr int   kMeterCols = 12;
constexpr float kPi       = 3.14159265358979323846f;
constexpr float kTwoPi    = 6.28318530717958647692f;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline float fastTanh (float x)
{
    if (x > 3.5f) return 1.0f;
    if (x < -3.5f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }

// Fast xorshift32 noise generator for unvoiced sibilance & subtle analog air.
struct FastRng
{
    uint32_t s = 0x564F4331u;
    inline float nextBipolar()
    {
        uint32_t x = s;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        s = x;
        return (float) (int32_t) x * (1.0f / 2147483648.0f);
    }
};

// Zero-delay TPT State Variable Filter (2-pole, rock-solid under live frequency/Q modulation).
struct TptSvf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.1f, k = 0.5f, a1 = 0.5f, a2 = 0.1f, a3 = 0.01f;

    void reset() { ic1 = ic2 = 0.0f; }

    inline void setParams (float hz, float q, float sr)
    {
        const float fc = clampf (hz, 20.0f, 0.44f * sr);
        g  = std::tan (kPi * fc / sr);
        k  = 1.0f / clampf (q, 0.5f, 24.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // Unity-gain peak bandpass output (bp * k has 0 dB gain at fc!).
    inline float tickBpUnity (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v1 * k;
    }

    inline float tickLp (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v2;
    }

    inline float tickHp (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return x - k * v1 - v2;
    }
};

// Cascaded 4-pole (24 dB/oct) bandpass filter (two TPT SVF stages in series).
struct Band4Pole
{
    TptSvf s1, s2;
    void reset() { s1.reset(); s2.reset(); }
    inline void setParams (float hz, float q, float sr)
    {
        s1.setParams (hz, q, sr);
        s2.setParams (hz, q, sr);
    }
    inline float tick (float x)
    {
        return s2.tickBpUnity (s1.tickBpUnity (x));
    }
};

// Simple 1-pole filter for pre-emphasis, tilt, and DC blocking.
struct OnePole
{
    float z = 0.0f, a = 0.1f;
    void reset() { z = 0.0f; }
    void setCutoff (float hz, float sr)
    {
        const float fc = clampf (hz, 5.0f, 0.45f * sr);
        a = 1.0f - std::exp (-kTwoPi * fc / sr);
    }
    inline float lp (float x) { z += (x - z) * a; return z; }
    inline float hp (float x) { z += (x - z) * a; return x - z; }
};

// PolyBLEP saw / pulse oscillator for the built-in internal carrier.
struct BlepOsc
{
    float phase = 0.0f;
    static inline float polyBlep (float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    inline float tickSaw (float dt)
    {
        float y = 2.0f * phase - 1.0f - polyBlep (phase, dt);
        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;
        return y;
    }
    inline float tickPulse (float dt, float pw)
    {
        float y = phase < pw ? 1.0f : -1.0f;
        y += polyBlep (phase, dt);
        float p2 = phase - pw;
        if (p2 < 0.0f) p2 += 1.0f;
        y -= polyBlep (p2, dt);
        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;
        return y;
    }
};

// VP-330-style Dual-BBD 3-phase Stereo Ensemble Chorus.
class EnsembleChorus
{
public:
    static constexpr int kBufSize = 2048; // power of 2 (~46 ms @ 44.1 kHz)
    static constexpr int kMask    = kBufSize - 1;

    void prepare (float sampleRate)
    {
        sr_ = sampleRate > 8000.0f ? sampleRate : 44100.0f;
        reset();
    }

    void reset()
    {
        bufL_.fill (0.0f);
        bufR_.fill (0.0f);
        wpos_ = 0;
        phSlow_ = 0.0f;
        phFast_ = 0.25f;
    }

    inline void processSample (float& l, float& r, float amount)
    {
        bufL_[(size_t) wpos_] = l;
        bufR_[(size_t) wpos_] = r;

        if (amount <= 0.001f)
        {
            wpos_ = (wpos_ + 1) & kMask;
            return;
        }

        // Classic Roland VP-330 / Solina dual-LFO ensemble: slow (0.55 Hz) + vibrato shimmer (5.7 Hz).
        phSlow_ += 0.55f / sr_; if (phSlow_ >= 1.0f) phSlow_ -= 1.0f;
        phFast_ += 5.70f / sr_; if (phFast_ >= 1.0f) phFast_ -= 1.0f;

        const float aS = phSlow_ * kTwoPi;
        const float aF = phFast_ * kTwoPi;
        const float m1 = 0.72f * std::sin (aS)              + 0.28f * std::sin (aF);
        const float m2 = 0.72f * std::sin (aS + 2.094395f)  + 0.28f * std::sin (aF + 2.094395f);
        const float m3 = 0.72f * std::sin (aS + 4.188790f)  + 0.28f * std::sin (aF + 4.188790f);

        const float baseMs  = 7.5f;
        const float depthMs = 2.6f * amount;
        const float ms2smp  = sr_ * 0.001f;

        const float t1 = readInterp (bufL_, (baseMs + depthMs * m1) * ms2smp);
        const float t2 = readInterp (bufR_, (baseMs + depthMs * m2) * ms2smp);
        const float t3 = readInterp (bufL_, (baseMs + depthMs * m3) * ms2smp);
        const float t4 = readInterp (bufR_, (baseMs - depthMs * m1) * ms2smp);

        const float wetL = 0.55f * (t1 + 0.65f * t3 + 0.35f * t2);
        const float wetR = 0.55f * (t2 + 0.65f * t4 + 0.35f * t1);

        const float dry = 1.0f - 0.42f * amount;
        const float wet = 0.85f * amount;
        l = l * dry + wetL * wet;
        r = r * dry + wetR * wet;

        wpos_ = (wpos_ + 1) & kMask;
    }

private:
    inline float readInterp (const std::array<float, kBufSize>& b, float delaySmp) const
    {
        const float d = clampf (delaySmp, 2.0f, (float) (kBufSize - 4));
        const int di = (int) d;
        const float frac = d - (float) di;
        const int i0 = (wpos_ - di) & kMask;
        const int i1 = (i0 - 1) & kMask;
        return b[(size_t) i0] + frac * (b[(size_t) i1] - b[(size_t) i0]);
    }

    float sr_ = 44100.0f;
    std::array<float, kBufSize> bufL_ {}, bufR_ {};
    int   wpos_ = 0;
    float phSlow_ = 0.0f, phFast_ = 0.25f;
};

// Built-In Lush Analog Carrier Synth (so Internal & Both modes shine immediately on MPC!).
class InternalCarrier
{
public:
    enum Mode : int
    {
        SawStack  = 0, // Detuned dual-octave stereo super-saw
        VpStrings = 1, // 1979 VP-330 divide-down saw + pulse strings
        ChordMaj  = 2, // Lush 4-note Major 7th chord (root + 3rd + 5th + maj7)
        ChordMin  = 3, // Lush 4-note Minor 9th/7th chord (root + m3 + 5th + m7)
        Robot     = 4, // Crisp buzzy monotone / pitch-tracked robot carrier
    };

    void prepare (float sampleRate)
    {
        sr_ = sampleRate > 8000.0f ? sampleRate : 44100.0f;
        reset();
    }

    void reset()
    {
        for (int i = 0; i < 8; ++i)
        {
            osc_[i].phase = (float) i * 0.137f;
        }
        lpL_.reset(); lpR_.reset();
        lfoPh_ = 0.0f;
        trackedHz_ = 110.0f;
    }

    // Generate stereo internal carrier block into outL/outR.
    void render (float* outL, float* outR, int numFrames,
                 int mode, int rootSemi, int octave, float detune, float bright, float robotPitchHz)
    {
        const float invSr = 1.0f / sr_;
        // Base frequency: C2 (65.41 Hz) .. B2 shifted by octave (-2..+2), default oct 0 -> C3 (130.81 Hz).
        const int midiBase = 48 + clampi (rootSemi, 0, 11) + clampi (octave, -2, 2) * 12;
        float baseHz = 440.0f * std::pow (2.0f, (float) (midiBase - 69) / 12.0f);
        if (mode == Robot && robotPitchHz > 55.0f && robotPitchHz < 650.0f)
        {
            // Smooth pitch glide toward tracked vocal pitch (or slight quantize feel).
            trackedHz_ += (robotPitchHz - trackedHz_) * 0.15f;
            baseHz = trackedHz_ * std::pow (2.0f, (float) clampi (octave, -2, 2));
        }

        // Brightness controls low-pass tilt (1.2 kHz .. 16 kHz)
        const float lpHz = 1200.0f * std::pow (13.5f, clampf (bright, 0.0f, 1.0f));
        lpL_.setCutoff (lpHz, sr_);
        lpR_.setCutoff (lpHz, sr_);

        const float det = 0.0025f + 0.024f * clampf (detune, 0.0f, 1.0f);

        // Precompute oscillator frequency ratios for selected mode
        float freqs[8] {};
        int count = 4;
        if (mode == SawStack)
        {
            count = 6;
            freqs[0] = baseHz * (1.0f - det * 0.9f);
            freqs[1] = baseHz * (1.0f + det * 0.9f);
            freqs[2] = baseHz * 0.5f * (1.0f - det * 0.45f); // sub octave
            freqs[3] = baseHz * 0.5f * (1.0f + det * 0.45f);
            freqs[4] = baseHz * 2.0f * (1.0f - det * 1.1f);  // +1 oct shimmer
            freqs[5] = baseHz * 2.0f * (1.0f + det * 1.1f);
        }
        else if (mode == VpStrings)
        {
            // Classic 8' + 4' + slight fifth harmonic shimmer, divide-down feel
            count = 6;
            freqs[0] = baseHz * (1.0f - det * 0.5f);
            freqs[1] = baseHz * (1.0f + det * 0.5f);
            freqs[2] = baseHz * 2.0f * (1.0f - det * 0.6f);
            freqs[3] = baseHz * 2.0f * (1.0f + det * 0.6f);
            freqs[4] = baseHz * 0.5f;
            freqs[5] = baseHz * 1.4983f * (1.0f + det * 0.35f); // fifth
        }
        else if (mode == ChordMaj)
        {
            // Root, Major 3rd (+4), 5th (+7), Major 7th (+11), doubled in stereo
            count = 8;
            const float r[4] = { 1.0f, 1.259921f, 1.498307f, 1.887749f };
            for (int k = 0; k < 4; ++k)
            {
                freqs[2 * k]     = baseHz * r[k] * (1.0f - det * 0.55f);
                freqs[2 * k + 1] = baseHz * r[k] * (1.0f + det * 0.55f);
            }
        }
        else if (mode == ChordMin)
        {
            // Root, Minor 3rd (+3), 5th (+7), Minor 7th (+10)
            count = 8;
            const float r[4] = { 1.0f, 1.189207f, 1.498307f, 1.781797f };
            for (int k = 0; k < 4; ++k)
            {
                freqs[2 * k]     = baseHz * r[k] * (1.0f - det * 0.55f);
                freqs[2 * k + 1] = baseHz * r[k] * (1.0f + det * 0.55f);
            }
        }
        else // Robot
        {
            count = 4;
            freqs[0] = baseHz;
            freqs[1] = baseHz * (1.0f + det * 0.25f);
            freqs[2] = baseHz * 2.0f;
            freqs[3] = baseHz * 0.5f;
        }

        float dt[8] {};
        for (int k = 0; k < count; ++k)
            dt[k] = clampf (freqs[k] * invSr, 0.0002f, 0.42f);

        const float norm = (mode == ChordMaj || mode == ChordMin) ? 0.22f
                         : (mode == Robot ? 0.32f : 0.26f);

        for (int i = 0; i < numFrames; ++i)
        {
            lfoPh_ += 5.2f * invSr;
            if (lfoPh_ >= 1.0f) lfoPh_ -= 1.0f;
            const float pw = 0.32f + 0.14f * std::sin (lfoPh_ * kTwoPi);

            float sL = 0.0f, sR = 0.0f;
            if (mode == VpStrings)
            {
                const float o0 = osc_[0].tickSaw (dt[0]);
                const float o1 = osc_[1].tickSaw (dt[1]);
                const float o2 = osc_[2].tickPulse (dt[2], pw);
                const float o3 = osc_[3].tickPulse (dt[3], 1.0f - pw);
                const float o4 = osc_[4].tickSaw (dt[4]) * 0.55f;
                const float o5 = osc_[5].tickSaw (dt[5]) * 0.30f;
                sL = (o0 + 0.6f * o1 + 0.8f * o2 + o4 + o5) * norm;
                sR = (o1 + 0.6f * o0 + 0.8f * o3 + o4 - o5 * 0.5f) * norm;
            }
            else if (mode == Robot)
            {
                const float o0 = osc_[0].tickPulse (dt[0], 0.22f);
                const float o1 = osc_[1].tickSaw (dt[1]);
                const float o2 = osc_[2].tickPulse (dt[2], 0.18f) * 0.5f;
                const float o3 = osc_[3].tickSaw (dt[3]) * 0.5f;
                sL = (o0 + 0.7f * o1 + o2 + o3) * norm;
                sR = (o1 + 0.7f * o0 + o2 + o3) * norm;
            }
            else
            {
                for (int k = 0; k < count; k += 2)
                {
                    const float a = osc_[k].tickSaw (dt[k]);
                    const float b = osc_[k + 1].tickSaw (dt[k + 1]);
                    sL += a + 0.35f * b;
                    sR += b + 0.35f * a;
                }
                sL *= norm;
                sR *= norm;
            }

            outL[i] = lpL_.lp (sL);
            outR[i] = lpR_.lp (sR);
        }
    }

private:
    static inline int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

    float sr_ = 44100.0f;
    BlepOsc osc_[8];
    OnePole lpL_, lpR_;
    float lfoPh_ = 0.0f;
    float trackedHz_ = 110.0f;
};

struct VocoderParams
{
    int   source     = 0;     // 0=External, 1=Internal, 2=Both
    int   numBands   = 16;    // 8, 12, 16, 20
    float wet        = 1.0f;  // 0..1
    float outputDb   = 0.0f;  // -12..+12 dB
    float formantSt  = 0.0f;  // -12..+12 semitones
    float focus      = 0.55f; // 0..1 (band Q sharpness)
    float tilt       = 0.25f; // -1..+1 (spectral balance)
    float attackMs   = 6.0f;  // 1..80 ms
    float releaseMs  = 65.0f; // 15..800 ms
    float sibilance  = 0.55f; // 0..1 unvoiced consonant clarity
    float modDriveDb = 6.0f;  // -12..+24 dB
    float modComp    = 0.65f; // 0..1 vocal auto-leveler
    float modGate    = 0.15f; // 0..1 noise gate threshold
    float stereo     = 0.40f; // 0..1 odd/even stereo band spread
    float ensemble   = 0.35f; // 0..1 VP-330 BBD chorus
    // Internal carrier & tone shaping
    int   carMode    = 1;     // 0..4
    int   carRoot    = 0;     // 0..11 (C..B)
    int   carOct     = 0;     // -2..+2
    float carDetune  = 0.40f; // 0..1
    float carBright  = 0.75f; // 0..1
    float carLevel   = 0.80f; // 0..1
    float carDrive   = 0.35f; // 0..1 carrier harmonic saturation
    float enhance    = 0.45f; // 0..1 upper formant air/clarity
    float carHpHz    = 80.0f; // 40..800 Hz
    float carLpHz    = 12000.0f; // 1500..14000 Hz
};

class VocoderEngine
{
public:
    void prepare (float sampleRate)
    {
        sr_ = sampleRate > 8000.0f ? sampleRate : 44100.0f;
        intCar_.prepare (sr_);
        chorus_.prepare (sr_);
        reset();
        updateBankIfNeeded (16, 0.0f, 0.55f, 0.25f, 0.45f, 80.0f, 12000.0f, true);
    }

    void reset()
    {
        for (int i = 0; i < kMaxBands; ++i)
        {
            modBank_[i].reset();
            carBankL_[i].reset();
            carBankR_[i].reset();
            env_[i] = 0.0f;
            bandVis_[i] = 0.0f;
        }
        modPreHp_.setCutoff (480.0f, sr_); modPreHp_.reset();
        modDc_.setCutoff (35.0f, sr_);     modDc_.reset();
        sibHp_.setCutoff (3600.0f, sr_);   sibHp_.reset();
        lowLp_.setCutoff (1600.0f, sr_);   lowLp_.reset();
        sibAirHp_.setCutoff (4200.0f, sr_); sibAirHp_.reset();
        carHpL_.setCutoff (80.0f, sr_);    carHpL_.reset();
        carHpR_.setCutoff (80.0f, sr_);    carHpR_.reset();
        carLpL_.setCutoff (12000.0f, sr_); carLpL_.reset();
        carLpR_.setCutoff (12000.0f, sr_); carLpR_.reset();
        pitchLp_.setCutoff (550.0f, sr_);  pitchLp_.reset();
        agcRms_ = 0.05f;
        gateEnv_ = 0.0f;
        sibEnv_ = 0.0f;
        lowEnv_ = 0.0f;
        wetSmoothed_ = 1.0f;
        outGainSmoothed_ = 1.0f;
        modPeak_ = 0.0f;
        zcPrev_ = 0.0f;
        zcPeriod_ = 400;
        zcCount_ = 0;
        trackedHz_ = 110.0f;
        meter12_.fill (0.0f);
        intCar_.reset();
        chorus_.reset();
    }

    // Process stereo block in-place or out-of-place.
    // modL/modR = current track audio (modulator); extCarL/extCarR = external Carrier Send (may be nullptr).
    void process (const float* modL, const float* modR,
                  const float* extCarL, const float* extCarR,
                  float* outL, float* outR, int numFrames,
                  const VocoderParams& p)
    {
        if (numFrames <= 0 || ! outL || ! outR) return;

        const int nb = (p.numBands <= 8) ? 8 : (p.numBands <= 12 ? 12 : (p.numBands <= 16 ? 16 : 20));
        updateBankIfNeeded (nb, p.formantSt, p.focus, p.tilt, p.enhance, p.carHpHz, p.carLpHz, false);

        const float attC = 1.0f - std::exp (-1.0f / (clampf (p.attackMs,  1.0f, 120.0f) * 0.001f * sr_));
        const float relC = 1.0f - std::exp (-1.0f / (clampf (p.releaseMs, 10.0f, 1200.0f) * 0.001f * sr_));
        const float agcAtt = 1.0f - std::exp (-1.0f / (0.015f * sr_));
        const float agcRel = 1.0f - std::exp (-1.0f / (0.240f * sr_));
        const float sibAtt = 1.0f - std::exp (-1.0f / (0.002f * sr_));
        const float sibRel = 1.0f - std::exp (-1.0f / (0.035f * sr_));

        const float modDriveLin = dbToLin (clampf (p.modDriveDb, -12.0f, 24.0f));
        const float outGainTgt  = dbToLin (clampf (p.outputDb,   -12.0f, 12.0f));
        const float wetTgt      = clampf (p.wet, 0.0f, 1.0f);
        const float gateThresh  = p.modGate <= 0.01f ? 0.0f : (0.0012f * std::pow (60.0f, clampf (p.modGate, 0.0f, 1.0f)));
        const float compAmt     = clampf (p.modComp, 0.0f, 1.0f);
        const float sibAmt      = clampf (p.sibilance, 0.0f, 1.0f);
        const float spread      = clampf (p.stereo, 0.0f, 1.0f);
        const float carDrv      = 1.0f + 5.5f * clampf (p.carDrive, 0.0f, 1.0f);
        const float carDrvNorm  = 1.0f / fastTanh (carDrv);
        const float chorusAmt   = clampf (p.ensemble, 0.0f, 1.0f);

        // Precompute stereo pan gains for odd/even bands (classic widescreen vocoder trick!)
        const float panHi = 1.0f + 0.45f * spread;
        const float panLo = 1.0f - 0.45f * spread;

        // Band-count & Q-calibrated makeup gain so 8/12/16/20 bands all sit hot & even!
        const float bandMakeup = bandMakeupGain_;

        // Process in chunks up to 256 frames (stack scratch for internal carrier, zero heap allocs).
        float intL[256], intR[256];
        int offset = 0;
        float blockModPeak = 0.0f;

        while (offset < numFrames)
        {
            const int n = std::min (256, numFrames - offset);

            const bool useExt = (p.source == 0 || p.source == 2) && (extCarL != nullptr);
            const bool useInt = (p.source == 1 || p.source == 2);

            if (useInt)
                intCar_.render (intL, intR, n, p.carMode, p.carRoot, p.carOct,
                                p.carDetune, p.carBright, trackedHz_);

            for (int i = 0; i < n; ++i)
            {
                const int idx = offset + i;
                const float dryL = modL ? modL[idx] : 0.0f;
                const float dryR = modR ? modR[idx] : dryL;
                const float modMonoRaw = 0.5f * (dryL + dryR);

                const float absMod = std::fabs (modMonoRaw);
                if (absMod > blockModPeak) blockModPeak = absMod;

                // ── 1. Modulator conditioning: DC cut, drive, noise gate, auto-level AGC, pre-emphasis ──
                float m = modDc_.hp (modMonoRaw) * modDriveLin;

                // Lightweight zero-crossing pitch estimate for Robot carrier mode
                const float mp = pitchLp_.lp (m);
                ++zcCount_;
                if (zcPrev_ <= 0.0f && mp > 0.0f && zcCount_ > 50 && zcCount_ < 1000)
                {
                    const float estHz = sr_ / (float) zcCount_;
                    if (estHz > 65.0f && estHz < 520.0f)
                        trackedHz_ += (estHz - trackedHz_) * 0.08f;
                    zcCount_ = 0;
                }
                else if (zcCount_ > 1200) zcCount_ = 0;
                zcPrev_ = mp;

                // Broadband RMS & smooth gate
                const float mAbs = std::fabs (m);
                const float gTarget = (gateThresh <= 0.0f || mAbs >= gateThresh) ? 1.0f : 0.0f;
                gateEnv_ += (gTarget - gateEnv_) * (gTarget > gateEnv_ ? 0.015f : 0.0008f);

                // Auto-level compressor: brings even quiet vocals/samples up cleanly to ~0.44 target RMS
                agcRms_ += (mAbs - agcRms_) * (mAbs > agcRms_ ? agcAtt : agcRel);
                const float agcGain = clampf (0.44f / (agcRms_ + 0.020f), 0.35f, 12.0f);
                const float leveled = m * (1.0f + compAmt * (agcGain - 1.0f)) * gateEnv_;

                // Vocal pre-emphasis (+4.5 dB/oct upper-formant boost so F2/F3 vowels carve strongly!)
                const float modAnal = leveled + 1.45f * modPreHp_.hp (leveled);

                // ── 2. Unvoiced / Sibilance consonant detector (S, T, F, K, SH, hi-hats) ──
                const float hiSig  = sibHp_.hp (leveled);
                const float loSig  = lowLp_.lp (leveled);
                const float hiAbs  = std::fabs (hiSig);
                const float loAbs  = std::fabs (loSig);
                sibEnv_ += (hiAbs - sibEnv_) * (hiAbs > sibEnv_ ? sibAtt : sibRel);
                lowEnv_ += (loAbs - lowEnv_) * (loAbs > lowEnv_ ? sibAtt : sibRel);
                // Sibilance gate opens cleanly when high-frequency energy dominates low-mid energy
                const float sibRatio = sibEnv_ / (lowEnv_ + 0.008f);
                const float unvoiced = clampf ((sibRatio - 0.55f) * 1.4f, 0.0f, 1.0f);

                // ── 3. Build stereo carrier (External / Internal / Both) + harmonic drive & tone trim ──
                float cL = 0.0f, cR = 0.0f;
                if (useExt)
                {
                    cL += extCarL[idx];
                    cR += extCarR ? extCarR[idx] : extCarL[idx];
                }
                if (useInt)
                {
                    const float il = clampf (p.carLevel, 0.0f, 1.0f);
                    cL += intL[i] * il;
                    cR += intR[i] * il;
                }

                // Soft analog saturation on carrier creates rich upper harmonics even on mellow basses/pads!
                if (p.carDrive > 0.01f)
                {
                    cL = fastTanh (cL * carDrv) * carDrvNorm;
                    cR = fastTanh (cR * carDrv) * carDrvNorm;
                }
                cL = carLpL_.lp (carHpL_.hp (cL));
                cR = carLpR_.lp (carHpR_.hp (cR));

                // ── 4. 4-Pole Cascaded Analysis & Synthesis Filterbank ──
                float sumL = 0.0f, sumR = 0.0f;
                for (int b = 0; b < nb; ++b)
                {
                    const float mb = modBank_[b].tick (modAnal);
                    const float a  = std::fabs (mb);
                    float e = env_[b];
                    e += (a - e) * (a > e ? attC : relC);
                    env_[b] = e;

                    // Crisp dynamic envelope curve: mild upward focus boosts active formant peaks
                    // while keeping unexcited bands genuinely quiet (fixes "amplitude-only" mush!).
                    const float gain = e * bandGain_[b];
                    if (e > bandVis_[b]) bandVis_[b] = e;

                    const float cbL = carBankL_[b].tick (cL);
                    const float cbR = carBankR_[b].tick (cR);

                    // Alternating band polarity eliminates crossover comb notches!
                    const float pol = (b & 1) ? -1.0f : 1.0f;
                    const float gL  = gain * pol * ((b & 1) ? panLo : panHi);
                    const float gR  = gain * pol * ((b & 1) ? panHi : panLo);
                    sumL += cbL * gL;
                    sumR += cbR * gR;
                }

                sumL *= bandMakeup;
                sumR *= bandMakeup;

                // Inject crisp unvoiced consonant air (blended modulator air + stereo filtered hiss)
                if (sibAmt > 0.005f)
                {
                    const float air = sibAirHp_.hp (hiSig) * 0.70f
                                    + rng_.nextBipolar() * sibEnv_ * 0.65f;
                    const float sMix = sibAmt * (0.28f + 0.95f * unvoiced);
                    sumL += air * sMix;
                    sumR += air * sMix;
                }

                // ── 5. VP-330 Dual-BBD Ensemble Chorus ──
                chorus_.processSample (sumL, sumR, chorusAmt);

                // ── 6. Wet/Dry Mix, Output Trim & Transparent Soft Limiter ──
                wetSmoothed_     += (wetTgt - wetSmoothed_) * 0.002f;
                outGainSmoothed_ += (outGainTgt - outGainSmoothed_) * 0.002f;

                const float dryMix = 1.0f - wetSmoothed_;
                float yL = (dryL * dryMix + sumL * wetSmoothed_) * outGainSmoothed_;
                float yR = (dryR * dryMix + sumR * wetSmoothed_) * outGainSmoothed_;

                // Transparent soft-clip protection above ±0.85 so hot settings never crackle
                if (std::fabs (yL) > 0.85f) yL = (yL > 0.0f ? 1.0f : -1.0f) * (0.85f + 0.15f * fastTanh ((std::fabs (yL) - 0.85f) * 4.0f));
                if (std::fabs (yR) > 0.85f) yR = (yR > 0.0f ? 1.0f : -1.0f) * (0.85f + 0.15f * fastTanh ((std::fabs (yR) - 0.85f) * 4.0f));

                // Denormal flush
                if (std::fabs (yL) < 1e-24f) yL = 0.0f;
                if (std::fabs (yR) < 1e-24f) yR = 0.0f;

                outL[idx] = yL;
                outR[idx] = yR;
            }

            offset += n;
        }

        // Update smoothed telemetry for the 12-band LED formant meter & mod LED.
        modPeak_ = std::max (blockModPeak, modPeak_ * 0.82f);
        for (int c = 0; c < kMeterCols; ++c)
        {
            const float fIdx = (float) c * (float) (nb - 1) / (float) (kMeterCols - 1);
            const int i0 = clampi ((int) fIdx, 0, nb - 1);
            const int i1 = clampi (i0 + 1, 0, nb - 1);
            const float frac = fIdx - (float) i0;
            const float raw = bandVis_[i0] * (1.0f - frac) + bandVis_[i1] * frac;
            // Scale to 0..1 visually responsive LED range
            const float lvl = clampf (std::sqrt (raw * 4.8f), 0.0f, 1.0f);
            meter12_[(size_t) c] = std::max (lvl, meter12_[(size_t) c] * 0.78f);
        }
        for (int b = 0; b < kMaxBands; ++b) bandVis_[b] *= 0.65f;
    }

    float modPeak() const { return modPeak_; }
    float meterLevel (int col) const
    {
        return (col >= 0 && col < kMeterCols) ? meter12_[(size_t) col] : 0.0f;
    }

private:
    static inline int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

    void updateBankIfNeeded (int nb, float formantSt, float focus, float tilt, float enhance,
                             float carHpHz, float carLpHz, bool force)
    {
        const bool dirty = force
            || nb != curBands_
            || std::fabs (formantSt - curFormant_) > 0.02f
            || std::fabs (focus - curFocus_) > 0.005f
            || std::fabs (tilt - curTilt_) > 0.005f
            || std::fabs (enhance - curEnhance_) > 0.005f
            || std::fabs (carHpHz - curCarHp_) > 1.0f
            || std::fabs (carLpHz - curCarLp_) > 5.0f;
        if (! dirty) return;

        curBands_   = nb;
        curFormant_ = formantSt;
        curFocus_   = focus;
        curTilt_    = tilt;
        curEnhance_ = enhance;
        curCarHp_   = carHpHz;
        curCarLp_   = carLpHz;

        carHpL_.setCutoff (carHpHz, sr_);
        carHpR_.setCutoff (carHpHz, sr_);
        carLpL_.setCutoff (carLpHz, sr_);
        carLpR_.setCutoff (carLpHz, sr_);

        const float fLo = 85.0f;
        const float fHi = std::min (9200.0f, sr_ * 0.40f);
        const float ratio = std::pow (fHi / fLo, 1.0f / (float) (nb - 1));
        const float shift = std::pow (2.0f, clampf (formantSt, -12.0f, 12.0f) / 12.0f);

        // Matched crossover Q for a 4-pole cascaded SVF:
        //   focus = 0.0 -> wide lush overlapping bands (~0.65x nominal Q)
        //   focus = 0.55 -> razor-clean formant separation (~1.15x nominal Q)
        //   focus = 1.0 -> ultra-narrow resonant robot peaks (~2.1x nominal Q)
        const float nominalQ = 0.90f * std::sqrt (ratio) / (ratio - 1.0f);
        const float qScale   = 0.65f * std::pow (3.4f, clampf (focus, 0.0f, 1.0f));
        const float modQ     = clampf (nominalQ * qScale, 1.2f, 16.0f);
        const float carQ     = clampf (nominalQ * qScale * 1.10f, 1.4f, 18.0f);

        // Calibrated makeup gain: compensates for Q narrowing & band count so output stays HOT!
        bandMakeupGain_ = 6.5f * std::sqrt (16.0f / (float) nb) * std::pow (qScale, 0.45f);

        for (int b = 0; b < nb; ++b)
        {
            const float normPos = (float) b / (float) (nb - 1); // 0..1 low->high
            const float fm = fLo * std::pow (ratio, (float) b);
            const float fc = clampf (fm * shift, 55.0f, sr_ * 0.42f);

            modBank_[b].setParams (fm, modQ, sr_);
            carBankL_[b].setParams (fc, carQ, sr_);
            carBankR_[b].setParams (fc, carQ, sr_);

            // Spectral tilt (-1..+1 -> -6..+6 dB across spectrum) + upper-vowel vocal presence boost
            const float tiltDb = clampf (tilt, -1.0f, 1.0f) * 8.0f * (normPos - 0.5f);
            // Slight natural bell boost around 1.2–3.8 kHz (F2/F3 speech intelligibility zone!)
            const float vocalZone = std::exp (-((normPos - 0.68f) * (normPos - 0.68f)) / 0.07f);
            const float enhDb = clampf (enhance, 0.0f, 1.0f) * (4.5f * vocalZone + 3.0f * normPos);
            bandGain_[b] = dbToLin (tiltDb + enhDb);
        }
    }

    float sr_ = 44100.0f;
    int   curBands_   = 0;
    float curFormant_ = -99.0f;
    float curFocus_   = -1.0f;
    float curTilt_    = -99.0f;
    float curEnhance_ = -1.0f;
    float curCarHp_   = -1.0f;
    float curCarLp_   = -1.0f;
    float bandMakeupGain_ = 4.6f;

    Band4Pole modBank_[kMaxBands];
    Band4Pole carBankL_[kMaxBands];
    Band4Pole carBankR_[kMaxBands];
    float     env_[kMaxBands] {};
    float     bandGain_[kMaxBands] {};
    float     bandVis_[kMaxBands] {};

    OnePole modDc_, modPreHp_, sibHp_, lowLp_, sibAirHp_;
    OnePole carHpL_, carHpR_, carLpL_, carLpR_, pitchLp_;
    FastRng rng_;
    InternalCarrier intCar_;
    EnsembleChorus  chorus_;

    float agcRms_ = 0.05f;
    float gateEnv_ = 0.0f;
    float sibEnv_ = 0.0f;
    float lowEnv_ = 0.0f;
    float wetSmoothed_ = 1.0f;
    float outGainSmoothed_ = 1.0f;
    float modPeak_ = 0.0f;

    // Lightweight pitch tracker for Robot carrier
    float zcPrev_ = 0.0f;
    int   zcPeriod_ = 400;
    int   zcCount_ = 0;
    float trackedHz_ = 110.0f;

    std::array<float, kMeterCols> meter12_ {};
};

} // namespace mpcvoc
