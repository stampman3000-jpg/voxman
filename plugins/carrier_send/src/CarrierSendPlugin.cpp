// Voxboy — Lock-Free Sidechain Carrier Transmitter for Voxman.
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
#include <string>
#include <thread>
#include <vector>

namespace mpcvoc {

enum SendParamIdx : int
{
    P_SEND_GAIN     = 0, // Harmless trim when MPC nudges param 0 on load
    P_SEND_BUS      = 1, // Bus 1..4 (choice 0..3)
    P_SEND_MON      = 2, // 0=Thru, 1=Mute (Send Only)
    P_SEND_TILT     = 3, // 0..100% high-frequency brighten for warm carriers
    P_SEND_DRIVE    = 4, // 0..100% soft analog harmonic saturation
    // Non-automatable UI telemetry
    P_SEND_METER    = 5, // 0..7 LED signal meter
    P_SEND_LINK_LED = 6, // 0=Idle, 1=Sending Thru, 2=Sending Muted
    P_SEND_STAT     = 7, // Status label counter
    P_SEND_COUNT    = 8
};

class CarrierSendPlugin final : public mpc::Plugin
{
public:
    CarrierSendPlugin() : mpc::Plugin (makeInfo())
    {
        using namespace mpc;
        auto addNonAuto = [&] (Param p) { p.automatable = false; addParam (p); };

        addParam (floatParam  ("gain",  "Send Gain",  -12.0f, 18.0f, 0.0f, "dB", 1));
        addParam (choiceParam ("bus",   "Send Bus",   { "Bus 1", "Bus 2", "Bus 3", "Bus 4" }, 0));
        addParam (choiceParam ("mon",   "Track Out",  { "Thru", "Mute" }, 0));
        addParam (floatParam  ("tilt",  "Brighten",   0.0f, 100.0f, 25.0f, "%", 0));
        addParam (floatParam  ("drive", "Harmonics",  0.0f, 100.0f, 0.0f,  "%", 0));

        addNonAuto (intParam ("meter", "Signal", 0, 7, 0));
        addNonAuto (intParam ("led",   "Active", 0, 2, 0));
        addNonAuto (intParam ("stat",  "Status", 0, 999, 0));

        // 4 clean factory presets
        addProgram ("Bus 1 Thru (Default)",   { 0.0f, 0.0f, 0.0f, 25.0f,  0.0f });
        addProgram ("Bus 1 Send Only (Mute)", { 3.0f, 0.0f, 1.0f, 40.0f, 20.0f });
        addProgram ("Warm Pad Brightener",    { 4.0f, 0.0f, 1.0f, 75.0f, 45.0f });
        addProgram ("Bus 2 Send Only (Mute)", { 3.0f, 1.0f, 1.0f, 40.0f, 20.0f });

        writer_.init (mapCarrierShm());
        for (auto& d : uiDirty_) d.store (false, std::memory_order_relaxed);
        worker_ = std::thread ([this] { uiWorkerLoop(); });
    }

    ~CarrierSendPlugin() override
    {
        stopWorker_.store (true, std::memory_order_release);
        if (worker_.joinable()) worker_.join();
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Voxboy";
        info.vendor       = "Stampman3000";
        info.uniqueId     = MPC_FOURCC ('V', 'X', 'B', 'Y');
        info.version      = 1000;
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.wantsMidi    = false;
        info.sendsMidi    = false;
        info.latencySamples = 0;
        info.tailSamples  = 0;
        return info;
    }

    void prepare (double sr, int maxBlockSize) override
    {
        sr_ = sr > 8000.0 ? (float) sr : 44100.0f;
        const int cap = std::max (maxBlockSize, 1024) + 64;
        sendL_.assign ((size_t) cap, 0.0f);
        sendR_.assign ((size_t) cap, 0.0f);
        tiltHpL_.setCutoff (900.0f, sr_); tiltHpL_.reset();
        tiltHpR_.setCutoff (900.0f, sr_); tiltHpR_.reset();
        gainSmoothed_ = dbToLin (get (P_SEND_GAIN));
        readyForHost_.store (true, std::memory_order_release);
    }

    void reset() override
    {
        tiltHpL_.reset();
        tiltHpR_.reset();
        peakHold_ = 0.0f;
        meterAtomic_.store (0, std::memory_order_relaxed);
    }

    void parameterChanged (int index, float) override
    {
        if (index == P_SEND_BUS || index == P_SEND_MON)
            bumpStatusCounter (P_SEND_STAT);
    }

    bool formatValue (int index, float plainValue, std::string& out) override
    {
        if (index == P_SEND_STAT)
        {
            const int bus = getInt (P_SEND_BUS) + 1;
            const bool muted = getInt (P_SEND_MON) == 1;
            const bool active = sendingAtomic_.load (std::memory_order_relaxed) != 0;
            char buf[48];
            if (! active)
                std::snprintf (buf, sizeof (buf), "BUS %d READY (%s)", bus, muted ? "MUTE" : "THRU");
            else
                std::snprintf (buf, sizeof (buf), "SENDING BUS %d • %s", bus, muted ? "MUTE" : "THRU");
            out = buf;
            return true;
        }
        if (index == P_SEND_GAIN)
        {
            char buf[24];
            std::snprintf (buf, sizeof (buf), "%+.1f dB", (double) plainValue);
            out = buf;
            return true;
        }
        if (index == P_SEND_TILT || index == P_SEND_DRIVE)
        {
            char buf[24];
            std::snprintf (buf, sizeof (buf), "%.0f%%", (double) plainValue);
            out = buf;
            return true;
        }
        return false;
    }

    void process (mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0) return;

        const float* inL = (ctx.inputs && ctx.numInputs > 0) ? ctx.inputs[0] : nullptr;
        const float* inR = (ctx.inputs && ctx.numInputs > 1) ? ctx.inputs[1] : inL;
        float* outL = (ctx.outputs && ctx.numOutputs > 0) ? ctx.outputs[0] : nullptr;
        float* outR = (ctx.outputs && ctx.numOutputs > 1) ? ctx.outputs[1] : nullptr;

        const int bus1Based = getInt (P_SEND_BUS) + 1;
        const bool muteThru = getInt (P_SEND_MON) == 1;
        const float gainTgt = dbToLin (clampf (get (P_SEND_GAIN), -12.0f, 18.0f));
        const float tiltAmt = clampf (get (P_SEND_TILT) * 0.01f, 0.0f, 1.0f) * 2.2f;
        const float drvAmt  = clampf (get (P_SEND_DRIVE) * 0.01f, 0.0f, 1.0f);
        const float drvGain = 1.0f + 5.0f * drvAmt;
        const float drvNorm = 1.0f / fastTanh (drvGain);

        const int cap = (int) sendL_.size();
        const int procN = std::min (n, cap);

        // Read inputs BEFORE writing outputs (MPC runs inserts in-place!).
        for (int i = 0; i < procN; ++i)
        {
            const float dryL = inL ? inL[i] : 0.0f;
            const float dryR = inR ? inR[i] : dryL;

            gainSmoothed_ += (gainTgt - gainSmoothed_) * 0.004f;

            float sL = dryL * gainSmoothed_;
            float sR = dryR * gainSmoothed_;
            if (tiltAmt > 0.01f)
            {
                sL += tiltHpL_.hp (sL) * tiltAmt;
                sR += tiltHpR_.hp (sR) * tiltAmt;
            }
            if (drvAmt > 0.01f)
            {
                sL = fastTanh (sL * drvGain) * drvNorm;
                sR = fastTanh (sR * drvGain) * drvNorm;
            }
            if (std::fabs (sL) < 1e-24f) sL = 0.0f;
            if (std::fabs (sR) < 1e-24f) sR = 0.0f;

            sendL_[(size_t) i] = sL;
            sendR_[(size_t) i] = sR;

            if (outL) outL[i] = muteThru ? 0.0f : (std::fabs (dryL) < 1e-24f ? 0.0f : dryL);
            if (outR) outR[i] = muteThru ? 0.0f : (std::fabs (dryR) < 1e-24f ? 0.0f : dryR);
        }
        // Handle any rare extra frames beyond cap
        for (int i = procN; i < n; ++i)
        {
            const float dryL = inL ? inL[i] : 0.0f;
            const float dryR = inR ? inR[i] : dryL;
            if (outL) outL[i] = muteThru ? 0.0f : dryL;
            if (outR) outR[i] = muteThru ? 0.0f : dryR;
        }

        const float pk = writer_.publish (bus1Based, sendL_.data(), sendR_.data(), procN,
                                          ctx.transport.samplePos, ctx.transport.valid, ctx.transport.playing);

        peakHold_ = std::max (pk, peakHold_ * 0.80f);
        const int meterStep = std::min (7, (int) (std::sqrt (clampf (peakHold_ * 1.4f, 0.0f, 1.0f)) * 7.5f));
        meterAtomic_.store (meterStep, std::memory_order_relaxed);
        sendingAtomic_.store (muteThru ? 2 : 1, std::memory_order_relaxed);
    }

private:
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
        int prevMeter = -1, prevSend = -1;
        int tick = 0;
        while (! stopWorker_.load (std::memory_order_acquire))
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
            if (stopWorker_.load (std::memory_order_acquire)) break;
            if (++tick < 6) continue;
            tick = 0;
            if (! readyForHost_.load (std::memory_order_acquire)) continue;

            const int m = meterAtomic_.load (std::memory_order_relaxed);
            if (m != prevMeter)
            {
                prevMeter = m;
                storeParamQuiet (P_SEND_METER, (float) m);
                uiDirty_[P_SEND_METER].store (true, std::memory_order_release);
            }
            const int s = sendingAtomic_.load (std::memory_order_relaxed);
            if (s != prevSend)
            {
                prevSend = s;
                storeParamQuiet (P_SEND_LINK_LED, (float) s);
                uiDirty_[P_SEND_LINK_LED].store (true, std::memory_order_release);
                bumpStatusCounter (P_SEND_STAT);
            }

            for (int i = 0; i < P_SEND_COUNT; ++i)
            {
                if (uiDirty_[(size_t) i].exchange (false, std::memory_order_acq_rel))
                    notifyHostParameterChanged (i);
            }
        }
    }

    float sr_ = 44100.0f;
    float gainSmoothed_ = 1.0f;
    float peakHold_ = 0.0f;
    OnePole tiltHpL_, tiltHpR_;
    std::vector<float> sendL_, sendR_;
    CarrierWriter writer_;

    std::atomic<bool> readyForHost_ { false };
    std::atomic<bool> stopWorker_ { false };
    std::atomic<int>  meterAtomic_ { 0 };
    std::atomic<int>  sendingAtomic_ { 0 };
    std::array<std::atomic<bool>, P_SEND_COUNT> uiDirty_ {};
    std::thread worker_;
};

} // namespace mpcvoc

using MpcCarrierSendPlugin = mpcvoc::CarrierSendPlugin;
MPC_PLUGIN_ENTRY (MpcCarrierSendPlugin)
