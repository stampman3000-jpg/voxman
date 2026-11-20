// End-to-End Two-Plugin VST2 Sidechain Link Test (loads Carrier Send + Vocoder .dylib/.so together).
#include "mpc_plugin.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <vector>

static int gPass = 0, gFail = 0;
static void check (bool ok, const char* name, const char* detail = "")
{
    if (ok) { ++gPass; std::printf ("PASS  %-48s %s\n", name, detail); }
    else    { ++gFail; std::printf ("FAIL  %-48s %s\n", name, detail); }
}

static double gSamplePos = 0.0;
static bool   gPlaying   = true;
static VstTimeInfo gTi {};

static intptr_t hostCb (AEffect*, int32_t op, int32_t, intptr_t, void*, float)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime)
    {
        gTi.samplePos = gSamplePos;
        gTi.sampleRate = 44100.0;
        gTi.tempo = 120.0;
        gTi.flags = kVstTempoValid | (gPlaying ? kVstTransportPlaying : 0);
        return (intptr_t) &gTi;
    }
    return 0;
}

static double rmsOf (const std::vector<float>& v)
{
    double s = 0.0;
    for (float x : v) s += (double) x * x;
    return std::sqrt (s / std::max ((size_t) 1, v.size()));
}

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "Usage: %s <vocoder.so|dylib> <carrier-send.so|dylib>\n", argv[0]);
        return 2;
    }

    void* hVoc  = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    void* hSend = dlopen (argv[2], RTLD_NOW | RTLD_LOCAL);
    check (hVoc != nullptr && hSend != nullptr, "Load Vocoder and Carrier Send VST2 binaries");
    if (! hVoc || ! hSend) return 1;

    using EntryFn = AEffect* (*) (audioMasterCallback);
    auto fnVoc  = (EntryFn) dlsym (hVoc,  "VSTPluginMain");
    auto fnSend = (EntryFn) dlsym (hSend, "VSTPluginMain");
    AEffect* eVoc  = fnVoc  ? fnVoc  (hostCb) : nullptr;
    AEffect* eSend = fnSend ? fnSend (hostCb) : nullptr;
    check (eVoc != nullptr && eSend != nullptr, "Instantiate both VST2 plugins (VXMN & VXBY)");
    if (! eVoc || ! eSend) return 1;

    check (eVoc->uniqueID == MPC_FOURCC ('V', 'X', 'M', 'N') &&
           eSend->uniqueID == MPC_FOURCC ('V', 'X', 'B', 'Y'),
           "Exact preserved UIDs (VXMN & VXBY)");

    const int blk = 128;
    for (AEffect* e : { eSend, eVoc })
    {
        e->dispatcher (e, effOpen, 0, 0, nullptr, 0.0f);
        e->dispatcher (e, effSetSampleRate, 0, 0, nullptr, 44100.0f);
        e->dispatcher (e, effSetBlockSize, 0, blk, nullptr, 0.0f);
        e->dispatcher (e, effMainsChanged, 0, 1, nullptr, 0.0f);
        e->dispatcher (e, effStartProcess, 0, 0, nullptr, 0.0f);
    }

    // Set Carrier Send to Bus 1 (param 1 = 0.0), Track Out = Mute/Send-Only (param 2 = 1.0)!
    eSend->setParameter (eSend, 1, 0.0f); // Bus 1
    eSend->setParameter (eSend, 2, 1.0f); // Mute dry thru!
    // Set Vocoder to strict External (param 2 = 1/3), Bus 1 (param 3 = 0.0), Wet 100% (param 1 = 1.0)
    eVoc->setParameter (eVoc, 2, 1.0f / 3.0f); // External only
    eVoc->setParameter (eVoc, 3, 0.0f);        // Bus 1
    eVoc->setParameter (eVoc, 1, 1.0f);        // Wet 100%

    std::vector<float> carL (blk), carR (blk), sendOutL (blk), sendOutR (blk);
    std::vector<float> modL (blk), modR (blk), vocOutL (blk), vocOutR (blk);
    float* sendIn[2]  = { carL.data(), carR.data() };
    float* sendOut[2] = { sendOutL.data(), sendOutR.data() };
    float* vocIn[2]   = { modL.data(), modR.data() };
    float* vocOut[2]  = { vocOutL.data(), vocOutR.data() };

    float phCar = 0.0f, phMod = 0.0f;
    double sendMuteRms = 0.0, vocExtRms = 0.0;

    // 1. Transport PLAYING: run 20 blocks
    gPlaying = true;
    for (int b = 0; b < 20; ++b)
    {
        gSamplePos = (double) (b * blk);
        for (int i = 0; i < blk; ++i)
        {
            carL[(size_t) i] = carR[(size_t) i] = (2.0f * phCar - 1.0f) * 0.45f;
            phCar += 110.0f / 44100.0f; if (phCar >= 1.0f) phCar -= 1.0f;
            modL[(size_t) i] = modR[(size_t) i] = 0.35f * std::sin (6.2831853f * phMod);
            phMod += 550.0f / 44100.0f; if (phMod >= 1.0f) phMod -= 1.0f;
        }
        eSend->processReplacing (eSend, sendIn, sendOut, blk);
        eVoc->processReplacing  (eVoc,  vocIn,  vocOut,  blk);
        if (b >= 12)
        {
            sendMuteRms = std::max (sendMuteRms, rmsOf (sendOutL));
            vocExtRms   = std::max (vocExtRms,   rmsOf (vocOutL));
        }
    }
    char msg[128];
    std::snprintf (msg, sizeof (msg), "sendMuteRms=%.5f vocExtRms=%.3f", sendMuteRms, vocExtRms);
    check (sendMuteRms < 1e-6 && vocExtRms > 0.15, "Cross-binary Bus 1 link (Mute Send-Only -> Vocoder)", msg);

    // 2. Transport STOPPED (live auditioning!): Vocoder must STILL receive Carrier Send continuously!
    gPlaying = false;
    double stopRms = 0.0;
    for (int b = 0; b < 12; ++b)
    {
        for (int i = 0; i < blk; ++i)
        {
            carL[(size_t) i] = carR[(size_t) i] = (2.0f * phCar - 1.0f) * 0.45f;
            phCar += 110.0f / 44100.0f; if (phCar >= 1.0f) phCar -= 1.0f;
            modL[(size_t) i] = modR[(size_t) i] = 0.35f * std::sin (6.2831853f * phMod);
            phMod += 550.0f / 44100.0f; if (phMod >= 1.0f) phMod -= 1.0f;
        }
        eSend->processReplacing (eSend, sendIn, sendOut, blk);
        eVoc->processReplacing  (eVoc,  vocIn,  vocOut,  blk);
        if (b >= 6) stopRms = std::max (stopRms, rmsOf (vocOutL));
    }
    std::snprintf (msg, sizeof (msg), "stoppedLiveRms=%.3f", stopRms);
    check (stopRms > 0.15, "Live sidechain works while MPC transport is stopped", msg);

    // 3. Mismatched bus in strict External mode -> cleanly quiet!
    eVoc->setParameter (eVoc, 3, 1.0f / 3.0f); // Switch Vocoder to Bus 2 (sender is on Bus 1)
    double unlinkedRms = 1.0;
    for (int b = 0; b < 15; ++b)
    {
        eVoc->processReplacing (eVoc, vocIn, vocOut, blk);
        if (b == 14) unlinkedRms = rmsOf (vocOutL);
    }
    std::snprintf (msg, sizeof (msg), "mismatchedBusRms=%.5f", unlinkedRms);
    check (unlinkedRms < 0.01, "Strict External mode goes quiet on unmatched bus", msg);

    // 4. Auto mode on unmatched bus -> seamlessly activates Internal VP-330 Carrier!
    eVoc->setParameter (eVoc, 2, 0.0f); // Auto mode
    double autoIntRms = 0.0;
    for (int b = 0; b < 12; ++b)
    {
        eVoc->processReplacing (eVoc, vocIn, vocOut, blk);
        if (b >= 6) autoIntRms = std::max (autoIntRms, rmsOf (vocOutL));
    }
    std::snprintf (msg, sizeof (msg), "autoFallbackIntRms=%.3f", autoIntRms);
    check (autoIntRms > 0.15, "Auto mode seamlessly falls back to Internal carrier", msg);

    for (AEffect* e : { eVoc, eSend })
    {
        e->dispatcher (e, effStopProcess, 0, 0, nullptr, 0.0f);
        e->dispatcher (e, effMainsChanged, 0, 0, nullptr, 0.0f);
        e->dispatcher (e, effClose, 0, 0, nullptr, 0.0f);
    }
    dlclose (hVoc);
    dlclose (hSend);

    std::printf ("\nVST2 Link Integration Summary: %d passed, %d failed\n", gPass, gFail);
    return gFail == 0 ? 0 : 1;
}
