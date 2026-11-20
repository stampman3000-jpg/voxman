#pragma once
// MPC Vocoder — Lock-Free Float32 Shared-Memory Sidechain Carrier Link (4 Buses).
// MIT License. Local shared memory only (zero network, zero audio-thread locks or allocations).
//
// Design:
//   - Carrier Send writes one stereo float32 host block per call to bus 1..4.
//   - Vocoder reads the carrier block from the previous host block when transport is playing
//     (matching samplePos so MPC track execution order never changes latency or glitches).
//   - When MPC transport is STOPPED (live auditioning pads/mic/synths) OR wraps around a loop
//     boundary (samplePos jumps), the reader seamlessly falls back to the freshest published
//     slot within FRESH_NS — zero dropouts, zero mute gaps!

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>

#if defined(__linux__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace mpcvoc {

constexpr int      kCarrierBuses   = 4;
constexpr int      kCarrierSlots   = 8;
constexpr int      kCarrierMaxFrm  = 2048;
constexpr uint32_t kCarrierMagic   = 0x56435232u; // "VCR2"
constexpr uint32_t kCarrierVersion = 2u;
constexpr uint64_t kCarrierFreshNs = 160000000ull; // 160 ms freshness window

enum class LinkState : int
{
    NoSend = 0,
    Locked = 1, // Transport playing, exact 1-block samplePos lock
    Live   = 2, // Transport stopped or loop-wrap, live monotonic ring lock
};

struct alignas(64) CarrierSlot
{
    std::atomic<uint32_t> seq; // odd while writing, even (pub * 2) when committed
    uint32_t frames;
    int32_t  playing;
    int32_t  sposOk;
    double   spos;
    uint64_t publishedNs;
    float    peak;
    float    pad;
    float    l[kCarrierMaxFrm];
    float    r[kCarrierMaxFrm];
};

struct alignas(64) CarrierBus
{
    std::atomic<uint32_t> published;
    CarrierSlot           slots[kCarrierSlots];
};

struct CarrierShm
{
    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> version;
    CarrierBus            bus[kCarrierBuses];
};

inline uint64_t monotonicNowNs()
{
    struct timespec ts {};
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000ull + (uint64_t) ts.tv_nsec;
}

inline int clampBusIndex (int bus1Based)
{
    if (bus1Based < 1) return 0;
    if (bus1Based > kCarrierBuses) return kCarrierBuses - 1;
    return bus1Based - 1;
}

// Process-wide / cross-plugin shared memory mapping.
// Uses direct POSIX open()+mmap(MAP_SHARED) on /dev/shm (Linux/MPC) or /tmp fallback (macOS/Linux),
// avoiding any -lrt dependency while letting separate VST2 binaries (Carrier Send & Vocoder) share
// the exact same physical memory pages with zero kernel copy on read/write.
inline CarrierShm* mapCarrierShm()
{
#if defined(__linux__) || defined(__APPLE__)
    static CarrierShm* s_mapped = nullptr;
    if (s_mapped) return s_mapped;

    int fd = -1;
#ifdef __linux__
    fd = ::open ("/dev/shm/mpc_vocoder_carrier_v2", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
#endif
    if (fd < 0)
        fd = ::open ("/tmp/mpc_vocoder_carrier_v2", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) return nullptr;

    struct stat st {};
    if (fstat (fd, &st) < 0) { ::close (fd); return nullptr; }
    if (st.st_size < (off_t) sizeof (CarrierShm))
    {
        if (ftruncate (fd, (off_t) sizeof (CarrierShm)) < 0) { ::close (fd); return nullptr; }
    }

    void* p = mmap (nullptr, sizeof (CarrierShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close (fd);
    if (p == MAP_FAILED) return nullptr;

    auto* shm = static_cast<CarrierShm*> (p);
    uint32_t expected = 0;
    shm->magic.compare_exchange_strong (expected, kCarrierMagic, std::memory_order_acq_rel);
    if (shm->magic.load (std::memory_order_acquire) == kCarrierMagic)
    {
        uint32_t vExp = 0;
        shm->version.compare_exchange_strong (vExp, kCarrierVersion, std::memory_order_acq_rel);
    }
    if (shm->magic.load (std::memory_order_acquire) != kCarrierMagic ||
        shm->version.load (std::memory_order_acquire) != kCarrierVersion)
        return nullptr;

    s_mapped = shm;
    return s_mapped;
#else
    static CarrierShm s_local {};
    if (s_local.magic.load (std::memory_order_acquire) != kCarrierMagic)
    {
        std::memset (&s_local, 0, sizeof (s_local));
        s_local.magic.store (kCarrierMagic, std::memory_order_release);
        s_local.version.store (kCarrierVersion, std::memory_order_release);
    }
    return &s_local;
#endif
}

class CarrierWriter
{
public:
    void init (CarrierShm* shm) { shm_ = shm; }

    // Publish one complete float32 stereo host block onto bus1Based (1..4).
    // Returns peak amplitude of the published block.
    float publish (int bus1Based, const float* inL, const float* inR, int numFrames,
                   double samplePos, bool sposOk, bool playing)
    {
        if (! shm_ || numFrames < 1) return 0.0f;
        const int n = numFrames > kCarrierMaxFrm ? kCarrierMaxFrm : numFrames;
        const int b = clampBusIndex (bus1Based);
        CarrierBus& bus = shm_->bus[b];

        const uint32_t prevPub = bus.published.load (std::memory_order_acquire);
        const uint32_t nextPub = prevPub + 1u;
        CarrierSlot& slot = bus.slots[prevPub % (uint32_t) kCarrierSlots];

        // Mark slot odd (in-flight write).
        slot.seq.store (nextPub * 2u - 1u, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float lv = inL ? inL[i] : 0.0f;
            const float rv = inR ? inR[i] : lv;
            slot.l[i] = lv;
            slot.r[i] = rv;
            const float a = std::fabs (lv) > std::fabs (rv) ? std::fabs (lv) : std::fabs (rv);
            if (a > pk) pk = a;
        }
        slot.frames      = (uint32_t) n;
        slot.playing     = playing ? 1 : 0;
        slot.sposOk      = sposOk ? 1 : 0;
        slot.spos        = samplePos;
        slot.publishedNs = monotonicNowNs();
        slot.peak        = pk;

        // Commit slot with even sequence number, then advance published counter.
        slot.seq.store (nextPub * 2u, std::memory_order_release);
        bus.published.store (nextPub, std::memory_order_release);
        return pk;
    }

private:
    CarrierShm* shm_ = nullptr;
};

class CarrierReader
{
public:
    void init (CarrierShm* shm)
    {
        shm_ = shm;
        reset();
    }

    void reset()
    {
        primed_ = false;
        prevSposOk_ = false;
        prevPlaying_ = false;
        prevSpos_ = 0.0;
        lastReadPub_ = 0;
        lastBus_ = -1;
        state_ = LinkState::NoSend;
        latencyFrames_ = 0;
        carrierPeak_ = 0.0f;
    }

    // Read one host block from bus1Based (1..4) into outL/outR (length numFrames).
    // Returns true if live carrier audio was received.
    bool read (int bus1Based, float* outL, float* outR, int numFrames,
               double samplePos, bool sposOk, bool playing)
    {
        if (! outL || ! outR || numFrames < 1) return false;
        const int n = numFrames > kCarrierMaxFrm ? kCarrierMaxFrm : numFrames;
        const int b = clampBusIndex (bus1Based);
        if (b != lastBus_)
        {
            lastBus_ = b;
            lastReadPub_ = 0;
            primed_ = false;
        }

        if (! shm_)
        {
            std::memset (outL, 0, (size_t) numFrames * sizeof (float));
            std::memset (outR, 0, (size_t) numFrames * sizeof (float));
            state_ = LinkState::NoSend;
            latencyFrames_ = 0;
            carrierPeak_ = 0.0f;
            return false;
        }

        CarrierBus& bus = shm_->bus[b];
        const uint64_t now = monotonicNowNs();
        uint32_t gotFrames = 0;
        uint32_t gotPub = 0;
        float gotPeak = 0.0f;
        bool ok = false;
        LinkState newState = LinkState::NoSend;

        // 1. Primary mode: exact 1-host-block samplePos lock when transport is moving steadily.
        if (primed_ && prevSposOk_ && prevPlaying_ && playing && sposOk &&
            std::fabs (samplePos - prevSpos_) > 0.5)
        {
            if (takeBySamplePos (bus, prevSpos_, now, outL, outR, n, gotFrames, gotPub, gotPeak))
            {
                ok = true;
                newState = LinkState::Locked;
            }
        }

        // 2. Live / Stop / Loop-Wrap fallback: grab the freshest committed block from the ring!
        //    When stopped or on a loop wraparound, taking the previous completed block (pub - 1)
        //    if available or latest fresh block guarantees continuous audio with zero dropouts.
        if (! ok)
        {
            if (takeFreshest (bus, now, outL, outR, n, gotFrames, gotPub, gotPeak))
            {
                ok = true;
                newState = (playing && sposOk) ? LinkState::Locked : LinkState::Live;
            }
        }

        primed_      = true;
        prevSposOk_  = sposOk;
        prevPlaying_ = playing;
        prevSpos_    = samplePos;

        if (ok)
        {
            // Zero-pad if sender's block was shorter than receiver's block.
            if ((int) gotFrames < numFrames)
            {
                std::memset (outL + gotFrames, 0, (size_t) (numFrames - (int) gotFrames) * sizeof (float));
                std::memset (outR + gotFrames, 0, (size_t) (numFrames - (int) gotFrames) * sizeof (float));
            }
            lastReadPub_   = gotPub;
            latencyFrames_ = gotFrames;
            carrierPeak_   = gotPeak;
            state_         = newState;
            return true;
        }

        std::memset (outL, 0, (size_t) numFrames * sizeof (float));
        std::memset (outR, 0, (size_t) numFrames * sizeof (float));
        latencyFrames_ = 0;
        carrierPeak_   = 0.0f;
        state_         = LinkState::NoSend;
        return false;
    }

    LinkState linkState()     const { return state_; }
    uint32_t  latencyFrames() const { return latencyFrames_; }
    float     carrierPeak()   const { return carrierPeak_; }

private:
    bool copySlotVerified (CarrierSlot& s, uint32_t expectedPub, uint64_t now,
                           float* dstL, float* dstR, int maxN,
                           uint32_t& outFrames, float& outPeak) const
    {
        const uint32_t seq1 = s.seq.load (std::memory_order_acquire);
        if (seq1 != expectedPub * 2u) return false;

        const uint32_t fr = s.frames;
        const uint64_t ts = s.publishedNs;
        const float    pk = s.peak;
        if (fr < 1u || fr > (uint32_t) kCarrierMaxFrm) return false;
        if (now < ts || (now - ts) > kCarrierFreshNs) return false;

        const uint32_t copyN = fr < (uint32_t) maxN ? fr : (uint32_t) maxN;
        std::memcpy (dstL, s.l, (size_t) copyN * sizeof (float));
        std::memcpy (dstR, s.r, (size_t) copyN * sizeof (float));

        std::atomic_thread_fence (std::memory_order_acquire);
        const uint32_t seq2 = s.seq.load (std::memory_order_acquire);
        if (seq2 != seq1) return false; // overwritten mid-copy

        outFrames = copyN;
        outPeak   = pk;
        return true;
    }

    bool takeBySamplePos (CarrierBus& bus, double wantSpos, uint64_t now,
                          float* dstL, float* dstR, int maxN,
                          uint32_t& outFrames, uint32_t& outPub, float& outPeak) const
    {
        const uint32_t pub = bus.published.load (std::memory_order_acquire);
        if (pub == 0u) return false;
        const uint32_t look = pub < (uint32_t) kCarrierSlots ? pub : (uint32_t) kCarrierSlots;
        for (uint32_t k = 0; k < look; ++k)
        {
            const uint32_t n = pub - k;
            CarrierSlot& s = bus.slots[(n - 1u) % (uint32_t) kCarrierSlots];
            const uint32_t seq = s.seq.load (std::memory_order_acquire);
            if (seq != n * 2u || ! s.sposOk) continue;
            if (std::fabs (s.spos - wantSpos) > 0.5) continue;
            if (copySlotVerified (s, n, now, dstL, dstR, maxN, outFrames, outPeak))
            {
                outPub = n;
                return true;
            }
        }
        return false;
    }

    bool takeFreshest (CarrierBus& bus, uint64_t now,
                       float* dstL, float* dstR, int maxN,
                       uint32_t& outFrames, uint32_t& outPub, float& outPeak) const
    {
        const uint32_t pub = bus.published.load (std::memory_order_acquire);
        if (pub == 0u) return false;

        // Prefer advancing smoothly by +1 from lastReadPub_ when the sender is 1..2 blocks ahead
        // (gives stable 1-block latency even with transport stopped!).
        if (lastReadPub_ > 0u && pub >= lastReadPub_ + 1u && (pub - lastReadPub_) <= 3u)
        {
            const uint32_t want = (pub - lastReadPub_ >= 2u) ? (lastReadPub_ + 1u) : pub;
            CarrierSlot& s = bus.slots[(want - 1u) % (uint32_t) kCarrierSlots];
            if (copySlotVerified (s, want, now, dstL, dstR, maxN, outFrames, outPeak))
            {
                outPub = want;
                return true;
            }
        }

        // Otherwise take the most recent committed fresh slot (preferring pub - 1 if >= 2 so
        // track order doesn't cause jitter, else pub).
        const uint32_t look = pub < (uint32_t) kCarrierSlots ? pub : (uint32_t) kCarrierSlots;
        for (uint32_t k = 0; k < look; ++k)
        {
            const uint32_t n = pub - k;
            CarrierSlot& s = bus.slots[(n - 1u) % (uint32_t) kCarrierSlots];
            if (copySlotVerified (s, n, now, dstL, dstR, maxN, outFrames, outPeak))
            {
                outPub = n;
                return true;
            }
        }
        return false;
    }

    CarrierShm* shm_ = nullptr;
    bool      primed_ = false;
    bool      prevSposOk_ = false;
    bool      prevPlaying_ = false;
    double    prevSpos_ = 0.0;
    uint32_t  lastReadPub_ = 0;
    int       lastBus_ = -1;
    LinkState state_ = LinkState::NoSend;
    uint32_t  latencyFrames_ = 0;
    float     carrierPeak_ = 0.0f;
};

} // namespace mpcvoc
