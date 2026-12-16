// Voxman — 8/12/16/20-Band 4-Pole TPT Vocoder with Lock-Free Voxboy Sidechain,
// Sibilance Consonant Clarity, Formant Shift, Built-In String/Chord/Robot Carrier & BBD Chorus.
// Built on the official Akai MPC Plugin Builder SDK (mpc_plugin.h). MIT License.

#include "../../../dsp/CarrierLink.h"
#include "../../../dsp/VocoderEngine.h"
#include "mpc_plugin.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace mpcvoc {

enum VocParamIdx : int
{
    P_OUTPUT      = 0,  // Harmless output trim (-12..+12 dB) when MPC nudges param 0 on load
    P_WET         = 1,  // Wet/Dry mix (0..100%)
    P_SOURCE      = 2,  // 0=Auto (Ext if live else Int), 1=External, 2=Internal, 3=Both
    P_BUS         = 3,  // Send Bus 1..4 (0..3)
    P_BANDS       = 4,  // 0=8, 1=12, 2=16, 3=20
    P_FORMANT     = 5,  // -12..+12 semitones
    P_FOCUS       = 6,  // 0..100% band Q sharpness
    P_TILT        = 7,  // -100..+100% spectral balance
    P_ATTACK      = 8,  // 1..80 ms
    P_RELEASE     = 9,  // 15..800 ms
    P_SIBILANCE   = 10, // 0..100% unvoiced consonant air
    P_MOD_DRIVE   = 11, // -12..+24 dB modulator preamp
    P_MOD_COMP    = 12, // 0..100% vocal auto-leveler
    P_MOD_GATE    = 13, // 0..100% noise gate
    P_STEREO      = 14, // 0..100% odd/even band spread
    P_ENSEMBLE    = 15, // 0..100% VP-330 dual-BBD chorus
    // Page 2: Internal Carrier & Tone
    P_CAR_MODE    = 16, // 0=Saw Stack, 1=VP Strings, 2=Chord Maj, 3=Chord Min, 4=Robot
    P_CAR_ROOT    = 17, // 0..11 (C..B)
    P_CAR_OCT     = 18, // 0..4 (-2..-1..0..+1..+2)
    P_CAR_DETUNE  = 19, // 0..100%
    P_CAR_BRIGHT  = 20, // 0..100%
    P_CAR_LEVEL   = 21, // 0..100%
    P_CAR_DRIVE   = 22, // 0..100% carrier harmonic saturation
    P_ENHANCE     = 23, // 0..100% vocal F2/F3 clarity
    P_CAR_HP      = 24, // 40..800 Hz
    P_CAR_LP      = 25, // 1500..14000 Hz
    // Non-automatable UI telemetry (26..41)
    P_METER_BASE  = 26, // 26..37: 12 vertical LED formant bars (0..7)
    P_LED_LINK    = 38, // 0=Off/NoSend, 1=Int, 2=Ext Locked, 3=Ext Live
    P_LED_MOD     = 39, // 0..3 Modulator signal LED
    P_STAT_LINK   = 40, // Link & latency status readout
    P_STAT_INFO   = 41, // Active preset & band readout
    P_COUNT       = 42
};

class VocoderPlugin final : public mpc::Plugin
{
public:
    VocoderPlugin() : mpc::Plugin (makeInfo()), engine_ (std::make_unique<VocoderEngine>())
    {
        registerParams();

        reader_.init (mapCarrierShm());
        for (auto& d : uiDirty_) d.store (false, std::memory_order_relaxed);
        for (auto& m : meterAtomic_) m.store (0, std::memory_order_relaxed);

        // Apply startup sound ("Classic Talk (Auto)") while keeping parameter defaults identical to 1.0.1.
        storeParamQuiet (P_FOCUS,      58.0f);
        storeParamQuiet (P_SIBILANCE,  58.0f);
        storeParamQuiet (P_STEREO,     42.0f);
        storeParamQuiet (P_CAR_BRIGHT, 78.0f);
        storeParamQuiet (P_CAR_LEVEL,  82.0f);
        storeParamQuiet (P_ENHANCE,    50.0f);

        worker_ = std::thread ([this] { uiWorkerLoop(); });
    }

    ~VocoderPlugin() override
    {
        stopWorker_.store (true, std::memory_order_release);
        if (worker_.joinable()) worker_.join();
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Voxman";
        info.vendor       = "Stampman3000";
        info.uniqueId     = MPC_FOURCC ('V', 'X', 'M', 'N');
        info.version      = 1100;
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.wantsMidi    = false;
        info.sendsMidi    = false;
        info.latencySamples = 0;
        info.tailSamples  = 44100;
        return info;
    }

    void prepare (double sr, int maxBlockSize) override
    {
        sr_ = sr > 8000.0 ? (float) sr : 44100.0f;
        engine_->prepare (sr_);
        const int cap = std::max (maxBlockSize, 1024) + 64;
        inL_.assign  ((size_t) cap, 0.0f);
        inR_.assign  ((size_t) cap, 0.0f);
        extL_.assign ((size_t) cap, 0.0f);
        extR_.assign ((size_t) cap, 0.0f);
        reader_.reset();
        readyForHost_.store (true, std::memory_order_release);
    }

    void reset() override
    {
        engine_->reset();
        reader_.reset();
    }

    void parameterChanged (int index, float) override
    {
        if (index == P_SOURCE || index == P_BUS)
            bumpStatusCounter (P_STAT_LINK);
        if (index == P_BANDS || index == P_CAR_MODE || index == P_CAR_ROOT)
            bumpStatusCounter (P_STAT_INFO);
    }

    bool formatValue (int index, float plainValue, std::string& out) override
    {
        char buf[64];
        if (index == P_STAT_LINK)
        {
            const int src = getInt (P_SOURCE);
            const int bus = getInt (P_BUS) + 1;
            const int st  = linkStateAtomic_.load (std::memory_order_relaxed);
            const uint32_t lat = latencyAtomic_.load (std::memory_order_relaxed);
            const uint32_t tenths = sr_ > 0.0f ? (uint32_t) std::lround ((double) lat * 10000.0 / (double) sr_) : 0u;

            if (src == 2) // Internal
            {
                static const char* kModes[5] = { "SAW STACK", "VP STRINGS", "CHORD MAJ", "CHORD MIN", "ROBOT" };
                const int cm = std::max (0, std::min (4, getInt (P_CAR_MODE)));
                std::snprintf (buf, sizeof (buf), "INT: %s", kModes[cm]);
            }
            else if (st == (int) LinkState::Locked)
            {
                std::snprintf (buf, sizeof (buf), "BUS %d LOCK • %u.%ums", bus, tenths / 10u, tenths % 10u);
            }
            else if (st == (int) LinkState::Live)
            {
                std::snprintf (buf, sizeof (buf), "BUS %d LIVE • %u.%ums", bus, tenths / 10u, tenths % 10u);
            }
            else if (src == 0) // Auto fallback to Internal
            {
                std::snprintf (buf, sizeof (buf), "AUTO->INT (NO BUS %d)", bus);
            }
            else if (src == 3) // Both, no ext
            {
                std::snprintf (buf, sizeof (buf), "INT ONLY (NO BUS %d)", bus);
            }
            else // External only
            {
                std::snprintf (buf, sizeof (buf), "NO SEND ON BUS %d", bus);
            }
            out = buf;
            return true;
        }
        if (index == P_STAT_INFO)
        {
            const char* pname = programName (currentProgram());
            static const int kBandTbl[4] = { 8, 12, 16, 20 };
            const int nb = kBandTbl[std::max (0, std::min (3, getInt (P_BANDS)))];
            std::snprintf (buf, sizeof (buf), "%.18s | %d BAND", (pname && pname[0]) ? pname : "Voxman", nb);
            out = buf;
            return true;
        }
        switch (index)
        {
            case P_OUTPUT:
            case P_MOD_DRIVE:
                std::snprintf (buf, sizeof (buf), "%+.1f dB", (double) plainValue);
                out = buf; return true;
            case P_FORMANT:
                std::snprintf (buf, sizeof (buf), "%+.1f st", (double) plainValue);
                out = buf; return true;
            case P_TILT:
                std::snprintf (buf, sizeof (buf), "%+.0f%%", (double) plainValue);
                out = buf; return true;
            case P_ATTACK:
            case P_RELEASE:
                std::snprintf (buf, sizeof (buf), "%.0f ms", (double) plainValue);
                out = buf; return true;
            case P_CAR_HP:
                std::snprintf (buf, sizeof (buf), "%.0f Hz", (double) plainValue);
                out = buf; return true;
            case P_CAR_LP:
                if (plainValue >= 1000.0f)
                    std::snprintf (buf, sizeof (buf), "%.1fk Hz", (double) (plainValue * 0.001f));
                else
                    std::snprintf (buf, sizeof (buf), "%.0f Hz", (double) plainValue);
                out = buf; return true;
            case P_WET:
            case P_FOCUS:
            case P_SIBILANCE:
            case P_MOD_COMP:
            case P_MOD_GATE:
            case P_STEREO:
            case P_ENSEMBLE:
            case P_CAR_DETUNE:
            case P_CAR_BRIGHT:
            case P_CAR_LEVEL:
            case P_CAR_DRIVE:
            case P_ENHANCE:
                std::snprintf (buf, sizeof (buf), "%.0f%%", (double) plainValue);
                out = buf; return true;
            default:
                return false;
        }
    }

    void process (mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0) return;
        const int cap = (int) inL_.size();
        if (cap <= 0) return;

        const float* srcL = (ctx.inputs && ctx.numInputs > 0) ? ctx.inputs[0] : nullptr;
        const float* srcR = (ctx.inputs && ctx.numInputs > 1) ? ctx.inputs[1] : srcL;
        float* dstL = (ctx.outputs && ctx.numOutputs > 0) ? ctx.outputs[0] : nullptr;
        float* dstR = (ctx.outputs && ctx.numOutputs > 1) ? ctx.outputs[1] : nullptr;
        if (! dstL) return;

        const int procN = std::min (n, cap);

        // Snapshot modulator input FIRST (MPC runs effects in-place!).
        for (int i = 0; i < procN; ++i)
        {
            inL_[(size_t) i] = srcL ? srcL[i] : 0.0f;
            inR_[(size_t) i] = srcR ? srcR[i] : inL_[(size_t) i];
        }

        // Read external Carrier Send bus once per host block.
        const int srcMode = getInt (P_SOURCE); // 0=Auto, 1=Ext, 2=Int, 3=Both
        const int bus1    = getInt (P_BUS) + 1;
        bool hasExt = false;
        if (srcMode != 2)
        {
            hasExt = reader_.read (bus1, extL_.data(), extR_.data(), procN,
                                   ctx.transport.samplePos, ctx.transport.valid, ctx.transport.playing);
        }
        else
        {
            reader_.reset();
        }

        // Resolve effective DSP source mode:
        //   Auto (0): External when Carrier Send is active, seamless Internal fallback when absent!
        //   External (1): Strict External (silent if no send)
        //   Internal (2): Strict Internal
        //   Both (3): External + Internal stacked
        VocoderParams vp;
        if (srcMode == 0)      vp.source = hasExt ? 0 : 1;
        else if (srcMode == 1) vp.source = 0;
        else if (srcMode == 2) vp.source = 1;
        else                   vp.source = 2;

        static const int kBandTbl[4] = { 8, 12, 16, 20 };
        vp.numBands   = kBandTbl[std::max (0, std::min (3, getInt (P_BANDS)))];
        vp.outputDb   = get (P_OUTPUT);
        vp.wet        = get (P_WET) * 0.01f;
        vp.formantSt  = get (P_FORMANT);
        vp.focus      = get (P_FOCUS) * 0.01f;
        vp.tilt       = get (P_TILT) * 0.01f;
        vp.attackMs   = get (P_ATTACK);
        vp.releaseMs  = get (P_RELEASE);
        vp.sibilance  = get (P_SIBILANCE) * 0.01f;
        vp.modDriveDb = get (P_MOD_DRIVE);
        vp.modComp    = get (P_MOD_COMP) * 0.01f;
        vp.modGate    = get (P_MOD_GATE) * 0.01f;
        vp.stereo     = get (P_STEREO) * 0.01f;
        vp.ensemble   = get (P_ENSEMBLE) * 0.01f;

        vp.carMode    = getInt (P_CAR_MODE);
        vp.carRoot    = getInt (P_CAR_ROOT);
        vp.carOct     = getInt (P_CAR_OCT) - 2;
        vp.carDetune  = get (P_CAR_DETUNE) * 0.01f;
        vp.carBright  = get (P_CAR_BRIGHT) * 0.01f;
        vp.carLevel   = get (P_CAR_LEVEL) * 0.01f;
        vp.carDrive   = get (P_CAR_DRIVE) * 0.01f;
        vp.enhance    = get (P_ENHANCE) * 0.01f;
        vp.carHpHz    = get (P_CAR_HP);
        vp.carLpHz    = get (P_CAR_LP);

        float* outRPtr = dstR ? dstR : dstL;
        engine_->process (inL_.data(), inR_.data(),
                          hasExt ? extL_.data() : nullptr,
                          hasExt ? extR_.data() : nullptr,
                          dstL, outRPtr, procN, vp);

        for (int i = procN; i < n; ++i)
        {
            dstL[i] = 0.0f;
            if (dstR) dstR[i] = 0.0f;
        }

        // Publish telemetry atomics (read every ~30 ms by background worker)
        for (int c = 0; c < kMeterCols; ++c)
        {
            const int step = std::min (7, (int) (engine_->meterLevel (c) * 7.6f));
            meterAtomic_[(size_t) c].store (step, std::memory_order_relaxed);
        }

        const int modLed = std::min (3, (int) (std::sqrt (clampf (engine_->modPeak() * 2.0f, 0.0f, 1.0f)) * 3.5f));
        modLedAtomic_.store (modLed, std::memory_order_relaxed);

        const int ls = (int) reader_.linkState();
        linkStateAtomic_.store (ls, std::memory_order_relaxed);
        latencyAtomic_.store (reader_.latencyFrames(), std::memory_order_relaxed);

        // Link LED state: 0=Off/NoSend(Red-dim), 1=Internal(Amber), 2=ExtLocked(Green), 3=ExtLive(Cyan)
        int ledState = 0;
        if (srcMode == 2) ledState = 1;
        else if (ls == (int) LinkState::Locked) ledState = 2;
        else if (ls == (int) LinkState::Live)   ledState = 3;
        else if (srcMode == 0 || srcMode == 3)  ledState = 1; // Auto/Both running Internal
        linkLedAtomic_.store (ledState, std::memory_order_relaxed);
    }

private:
    void registerParams()
    {
        using namespace mpc;
        auto addNonAuto = [&] (Param p) { p.automatable = false; addParam (p); };

        addParam (floatParam  ("output",     "Output",      -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam (floatParam  ("wet",        "Wet / Dry",   0.0f, 100.0f, 100.0f, "%", 0));
        addParam (choiceParam ("source",     "Source",      { "Auto", "External", "Internal", "Both" }, 0));
        addParam (choiceParam ("bus",        "Send Bus",    { "Bus 1", "Bus 2", "Bus 3", "Bus 4" }, 0));
        addParam (choiceParam ("bands",      "Bands",       { "8", "12", "16", "20" }, 2));
        addParam (floatParam  ("formant",    "Formant",     -12.0f, 12.0f, 0.0f, "st", 1));
        addParam (floatParam  ("focus",      "Focus / Q",   0.0f, 100.0f, 55.0f, "%", 0));
        addParam (floatParam  ("tilt",       "Tilt",        -100.0f, 100.0f, 25.0f, "%", 0));
        addParam (floatParam  ("attack",     "Attack",      1.0f, 80.0f, 6.0f, "ms", 0));
        addParam (floatParam  ("release",    "Release",     15.0f, 800.0f, 65.0f, "ms", 0));
        addParam (floatParam  ("sibilance",  "Sibilance",   0.0f, 100.0f, 55.0f, "%", 0));
        addParam (floatParam  ("mod_drive",  "Mod Drive",   -12.0f, 24.0f, 6.0f, "dB", 1));
        addParam (floatParam  ("mod_comp",   "Auto Level",  0.0f, 100.0f, 65.0f, "%", 0));
        addParam (floatParam  ("mod_gate",   "Mod Gate",    0.0f, 100.0f, 15.0f, "%", 0));
        addParam (floatParam  ("stereo",     "Stereo",      0.0f, 100.0f, 40.0f, "%", 0));
        addParam (floatParam  ("ensemble",   "Ensemble",    0.0f, 100.0f, 35.0f, "%", 0));

        addParam (choiceParam ("car_mode",   "Int Mode",    { "Saw Stack", "VP Strings", "Chord Maj", "Chord Min", "Robot" }, 1));
        addParam (choiceParam ("car_root",   "Root Note",   { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
        addParam (choiceParam ("car_oct",    "Octave",      { "-2", "-1", "0", "+1", "+2" }, 2));
        addParam (floatParam  ("car_detune", "Detune",      0.0f, 100.0f, 40.0f, "%", 0));
        addParam (floatParam  ("car_bright", "Brightness",  0.0f, 100.0f, 75.0f, "%", 0));
        addParam (floatParam  ("car_level",  "Int Level",   0.0f, 100.0f, 80.0f, "%", 0));
        addParam (floatParam  ("car_drive",  "Car Drive",   0.0f, 100.0f, 35.0f, "%", 0));
        addParam (floatParam  ("enhance",    "Vocal Air",   0.0f, 100.0f, 45.0f, "%", 0));
        addParam (floatParam  ("car_hp",     "Car LoCut",   40.0f, 800.0f, 80.0f, "Hz", 0));
        addParam (floatParam  ("car_lp",     "Car HiCut",   1500.0f, 14000.0f, 12000.0f, "Hz", 0));

        // 26..37: 12 live band meters
        for (int c = 0; c < kMeterCols; ++c)
        {
            char id[16], nm[16];
            std::snprintf (id, sizeof (id), "m%02d", c);
            std::snprintf (nm, sizeof (nm), "Band %d", c + 1);
            addNonAuto (intParam (id, nm, 0, 7, 0));
        }
        addNonAuto (intParam ("led_link", "Link LED", 0, 3, 0));
        addNonAuto (intParam ("led_mod",  "Mod LED",  0, 3, 0));
        addNonAuto (intParam ("stat_lnk", "Link",     0, 999, 0));
        addNonAuto (intParam ("stat_inf", "Info",     0, 999, 0));
    }

    void storeParamQuiet (int idx, float plain)
    {
        if (idx < 0 || idx >= numParams()) return;
        values_[(size_t) idx]->store (params_[(size_t) idx].toNormalised (plain), std::memory_order_relaxed);
    }

    void bumpStatusCounter (int idx)
    {
        const int next = (getInt (idx) + 1) % 999;
        storeParamQuiet (idx, (float) next);
        uiDirty_[(size_t) idx].store (true, std::memory_order_release);
    }

    void uiWorkerLoop()
    {
        std::array<int, kMeterCols> prevM {};
        prevM.fill (-1);
        int prevLinkLed = -1, prevModLed = -1, prevLinkSt = -1, prevProg = -1;
        uint32_t prevLat = 999999u;
        int tick = 0;

        while (! stopWorker_.load (std::memory_order_acquire))
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
            if (stopWorker_.load (std::memory_order_acquire)) break;
            if (++tick < 6) continue; // ~30 ms UI cadence
            tick = 0;
            if (! readyForHost_.load (std::memory_order_acquire)) continue;

            const int prog = currentProgram();
            if (prog != prevProg)
            {
                prevProg = prog;
                bumpStatusCounter (P_STAT_INFO);
                bumpStatusCounter (P_STAT_LINK);
            }

            for (int c = 0; c < kMeterCols; ++c)
            {
                const int v = meterAtomic_[(size_t) c].load (std::memory_order_relaxed);
                if (v != prevM[(size_t) c])
                {
                    prevM[(size_t) c] = v;
                    storeParamQuiet (P_METER_BASE + c, (float) v);
                    uiDirty_[(size_t) (P_METER_BASE + c)].store (true, std::memory_order_release);
                }
            }

            const int ll = linkLedAtomic_.load (std::memory_order_relaxed);
            if (ll != prevLinkLed)
            {
                prevLinkLed = ll;
                storeParamQuiet (P_LED_LINK, (float) ll);
                uiDirty_[P_LED_LINK].store (true, std::memory_order_release);
            }

            const int ml = modLedAtomic_.load (std::memory_order_relaxed);
            if (ml != prevModLed)
            {
                prevModLed = ml;
                storeParamQuiet (P_LED_MOD, (float) ml);
                uiDirty_[P_LED_MOD].store (true, std::memory_order_release);
            }

            const int ls = linkStateAtomic_.load (std::memory_order_relaxed);
            const uint32_t lat = latencyAtomic_.load (std::memory_order_relaxed);
            if (ls != prevLinkSt || lat != prevLat)
            {
                prevLinkSt = ls;
                prevLat = lat;
                bumpStatusCounter (P_STAT_LINK);
            }

            for (int i = 0; i < P_COUNT; ++i)
            {
                if (uiDirty_[(size_t) i].exchange (false, std::memory_order_acq_rel))
                    notifyHostParameterChanged (i);
            }
        }
    }

    float sr_ = 44100.0f;
    std::unique_ptr<VocoderEngine> engine_;
    CarrierReader reader_;
    std::vector<float> inL_, inR_, extL_, extR_;

    std::atomic<bool> readyForHost_ { false };
    std::atomic<bool> stopWorker_ { false };
    std::array<std::atomic<int>, kMeterCols> meterAtomic_ {};
    std::atomic<int>      linkLedAtomic_ { 0 };
    std::atomic<int>      modLedAtomic_ { 0 };
    std::atomic<int>      linkStateAtomic_ { 0 };
    std::atomic<uint32_t> latencyAtomic_ { 0 };
    std::array<std::atomic<bool>, P_COUNT> uiDirty_ {};
    std::thread worker_;
};

} // namespace mpcvoc

using MpcVocoderPlugin = mpcvoc::VocoderPlugin;
MPC_PLUGIN_ENTRY (MpcVocoderPlugin)
