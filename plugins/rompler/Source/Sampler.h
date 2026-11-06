#pragma once

#include "BandLimitedInterpolator.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <x10/instrument/RegionIndex.h>
#include <x10/dsp/nonlinear/Curves.h>
#include <x10/dsp/nonlinear/Adaa1.h>
#include <x10/dsp/filter/TptSvf.h>
#include <x10/dsp/envelope/Adsr.h>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace aod
{
class SF2Loader;

struct Sample
{
    // A view: the decoded audio belongs to the loader (or the test) and is
    // shared by every zone that plays the same recording.
    std::span<const float> data;
    int sampleRate = 48000;
    int loopStart = 0;
    int loopEnd = 0;
    bool loopEnabled = false;
    // SoundFont mode 1 keeps looping through the release; mode 3 plays on to
    // the end of the sample once the key is up.
    bool loopInRelease = false;
    // SoundFont amplitude generators are resolved at load time.  Keeping the
    // region data next to the decoded PCM lets the audio thread apply it using
    // only the Sample pointer it already owns.
    x10::instrument::Envelope volumeEnvelope {};
    // The zone's modulation envelope and its two depth generators. Both depths
    // are in cents and both default to zero, which is a true no-op: the voice
    // checks them before ticking a second envelope at all, so a preset without
    // modulation pays nothing and sounds exactly as it did before.
    x10::instrument::Envelope modulationEnvelope {};
    float modEnvToPitchCents  = 0.0f;
    float modEnvToFilterCents = 0.0f;
    float attenuationDb = 0.0f;
    float pan = 0.0f;
    std::uint8_t exclusiveClass = 0;
    float filterCutoffHz = 19912.13f;
    float filterResonanceDb = 0.0f;
    // Pitch mapping: the sample plays back untransposed when the played MIDI
    // note equals rootKey. tuneCents is a constant offset; scaleTuningCentsPerKey
    // is the per-key pitch step (100 = normal chromatic, 0 = pinned to rootKey).
    float rootKey = 60.0f;
    float tuneCents = 0.0f;
    float scaleTuningCentsPerKey = 100.0f;
    // genKeynum / genVelocity: -1 plays what was received, otherwise the voice
    // sounds this key or velocity whatever note triggered the zone.
    int keyOverride = -1;
    int velocityOverride = -1;
};

class Voice
{
public:
    /** Drive amount 1.0 pushes this much gain into the curve. */
    static constexpr float kMaxDriveDb = 24.0f;

    /**
        Per-voice nonlinear drive with first-order antiderivative antialiasing.

        A separate type rather than an inline formula so the alias gate can
        measure the stage the audio path actually uses instead of a copy of it.
        Each curve keeps its own ADAA state, because a cached antiderivative value
        is only meaningful to the curve that produced it; entering another curve
        with stale state would be a mismatched F1 and can spike.

        Cost is one antiderivative evaluation per sample where the previous code
        evaluated the curve itself. logCosh is two library calls, so the CPU
        matrix is recorded next to this change rather than assumed.
    */
    class Drive
    {
    public:
        /** The curve is level-matched here: curve(gain * ref) maps back to ref. */
        static constexpr float kReferenceLevel = 0.7f;

        /**
            Selects antiderivative antialiasing.

            Off by default because it changes the sound of every patch with
            DRIVE above zero: first-order ADAA evaluates a two-point average in
            the small-signal limit, which measured 11.7 dB down at 20 kHz. The
            alias gain and that cost are both pinned by tests, so enabling this
            is a listening decision rather than a hidden default change.
        */
        void setAntialiasing (bool shouldAntialias) noexcept { antialias_ = shouldAntialias; }
        [[nodiscard]] bool antialiasing() const noexcept { return antialias_; }

        /**
            @returns @p x blended with the driven signal by @p blend (0 = dry):
            x + blend * (curve(gain * x) * ref / curve(gain * ref) - x).
        */
        [[nodiscard]] float process (float x, int curveId, float blend, float gain) noexcept;
        void reset() noexcept;

    private:
        [[nodiscard]] float curveValue (float driven, int curveId) noexcept;
        [[nodiscard]] static float directValue (float driven, int curveId) noexcept;

        x10::dsp::Adaa1<x10::dsp::curves::Tanh> tanh_;
        x10::dsp::Adaa1<x10::dsp::curves::Tube> tube_;
        x10::dsp::Adaa1<x10::dsp::curves::Transformer> transformer_;
        int lastCurveId_ = -1;
        std::uint32_t lastGainBits_ = 0;
        float makeup_ = 1.0f;
        bool antialias_ = false;
    };

    Voice();
    ~Voice();
    void start(const Sample* sample, int midiNote, float velocity,
               const SF2Loader* sampleOwner = nullptr) noexcept;
    /**
        Legato retarget: changes the sounding note/pitch of an already-active
        voice without resetting the envelope, phase or loop state. Used when
        CC65 (legato) is held and a new key is pressed while another is still
        down, so the pitch glides on the same voice instead of a fresh attack.
        No-op if the voice is not currently active.
    */
    void retarget(const Sample* sample, int midiNote,
                  const SF2Loader* sampleOwner = nullptr) noexcept;
    /**
        SoundFont exclusiveClass choke: fades this voice out quickly instead of
        cutting it, so the retrigger cannot click. No-op when not active.
    */
    void choke() noexcept;
    /** Immediately retires the slot and clears its current note ownership. */
    void retire() noexcept;
    /** Begins the release phase; the voice deactivates once the ADSR fades to zero. */
    void stop() noexcept;
    [[nodiscard]] bool isActive() const noexcept { return active_; }
    /** True while in the Release stage, before the slot is retired. */
    [[nodiscard]] bool isReleasing() const noexcept;
    /** The note this voice is currently sounding (or -1 once it has no note). */
    [[nodiscard]] int note() const noexcept { return midiNote_; }
    /** Current ADSR level, updated per rendered sample for deterministic stealing. */
    [[nodiscard]] float envelopeLevel() const noexcept { return envelopeLevel_; }
    /** SoundFont pan for this zone, in the normalized [-1, 1] convention. */
    [[nodiscard]] float samplePan() const noexcept { return sample_ != nullptr ? sample_->pan : 0.0f; }
    [[nodiscard]] std::uint8_t exclusiveClass() const noexcept
    {
        return sample_ != nullptr ? sample_->exclusiveClass : 0;
    }
    /** Monotonic sequence assigned by VoicePool on every fresh attack. */
    [[nodiscard]] std::uint64_t startSequence() const noexcept { return startSequence_; }
    void setStartSequence(std::uint64_t sequence) noexcept { startSequence_ = sequence; }

    /**
        sustainLevel is normalized: 0.0 is silence and 1.0 is unity gain.

        driveAmount is the knob as 0..1 and velToDrive the velocity scaling as
        -1..1: d = clamp(driveAmount * (1 + velToDrive * (velocity - 1)), 0, 1)
        is both the dry/wet blend and, as kMaxDriveDb * d, the gain into the
        curve. 0 is an exact bypass; see Drive::process for the level matching.
    */
    void render(float* output, int numSamples, int hostSampleRate, float driveAmount, float velToDrive,
                int curveId, int filterRouting, float filterOffsetCents,
                float attackMs, float decayMs, float sustainLevel, float releaseMs,
                float pitchBendSemitones, float vibratoDepthCents,
                const BandLimitedInterpolator& interpolator) noexcept;

private:
    const Sample* sample_ = nullptr;
    const SF2Loader* sampleOwner_ = nullptr;
    double phase_ = 0.0;
    float velocity_ = 0.0f;
    /** SoundFont velocity curve, applied instead of a linear multiply. */
    float velocityGain_ = 1.0f;
    bool active_ = false;
    juce::SmoothedValue<float> driveSmooth_;
    bool driveNeedsReset_ = true;
    std::uint32_t steadyDriveBits_ = 0;
    float steadyDriveGain_ = 1.0f;
    bool steadyDriveCacheValid_ = false;
    int midiNote_ = -1;
    float envelopeLevel_ = 0.0f;
    float attenuationGain_ = 1.0f;
    // SoundFont release for the current zone, in milliseconds. Used as a floor
    // for the ADSR release so the UI knob can extend but not shorten below it.
    float zoneReleaseMs_ = 0.0f;
    std::uint64_t startSequence_ = 0;

    // Per-voice vibrato LFO phase, in radians. Advances at a fixed musical
    // rate (see kVibratoRateHz in Sampler.cpp) independent of pitch bend;
    // reset on start() so every fresh attack begins at a consistent phase.
    double vibratoPhase_ = 0.0;

    /** The global ADSR from the panel knobs; its release carries the zone's as a floor. */
    x10::dsp::Adsr adsr_;
    /**
        The zone's own SoundFont volume envelope: delay/attack/hold/decay/sustain
        with the dB-linear decay the format specifies. Its release time is not an
        independent note-off fade: it is handed to adsr_ as a lower bound
        (zoneReleaseMs_). Only exclusiveClass choking releases this one directly.
    */
    x10::dsp::Adsr zoneEnvelope_;
    /** The zone modulation envelope (linear), ticked only when the sample states a depth. */
    x10::dsp::Adsr modulationEnvelope_;
    Drive drive_;
    // Bit-pattern hash of the last pushed envelope parameter block; see render()
    // for why we must not re-push identical values every block.
    std::uint32_t envParamHash_ = 0;

    // Loop state: while looping, phase_ wraps back to loopStart_ once it passes
    // loopEnd_. Cleared by start() so a retriggered voice always begins from
    // the sample head.
    int loopStart_ = 0;
    int loopEnd_ = 0;
    bool loopEnabled_ = false;
    bool loopInRelease_ = false;
    // Before the first wrap the sample head must remain readable. Once a
    // voice has crossed the loop seam, taps below loopStart_ are allowed to
    // wrap to the loop tail for a continuous band-limited read.
    bool hasLoopWrapped_ = false;

    // Playback rate in source frames per output sample. 1.0 plays the sample at
    // its recorded pitch; a higher MIDI note advances faster, a lower one
    // slower. Computed once at start()/retarget() from the note, rootKey and
    // tunings. Pitch bend and vibrato are applied as an additional per-sample
    // multiplier inside render(), never baked into this cached rate, so a
    // live wheel/CC1 change takes effect immediately without a fresh attack.
    double playRate_ = 1.0;

    [[nodiscard]] double computePlayRate(const Sample* sample, int midiNote) const noexcept;

    x10::dsp::TptSvf filter_;
    bool filterNeedsPrepare_ = true;
    int filterSampleRate_ = 0;
    const Sample* filterParameterSample_ = nullptr;
    std::uint32_t filterParameterOffsetBits_ = 0;
    bool filterParametersCached_ = false;
    /** Latched at start()/retarget(): true when the bound sample states any
        modEnv depth. Cached because the check gates a per-block envelope tick
        and a per-sub-block filter update, and the sample is immutable while a
        voice holds it. */
    bool modulationActive_ = false;
    /** Filter Q for the bound sample, kept so a modEnv sweep can change only
        the cutoff without recomputing the resonance term every sub-block. */
    float filterQ_ = 0.7071068f;

    void bindSample(const Sample* sample, const SF2Loader* sampleOwner) noexcept;
    void detachSample() noexcept;
    /** Latches whether the newly bound sample needs its modulation envelope,
        and (re)starts that envelope. Called from start() and retarget() so a
        legato move onto a different zone cannot inherit the previous zone's
        modulation state. */
    void bindModulation (const Sample* sample) noexcept;
};

class VoicePool
{
public:
    static constexpr int maxVoices = 128;
    static constexpr std::size_t maxLayersPerNote = 8;

    explicit VoicePool(int numVoices = maxVoices)
        : voices_(static_cast<std::size_t>(juce::jmax (1, numVoices)))
        // Construct the immutable sinc table before any render call. Its
        // function-local static initialisation can take a lock, so it must not
        // first occur on the audio thread.
        , interpolator_(&BandLimitedInterpolator::shared())
        , polyphony_(static_cast<int>(voices_.size()))
    {}

    [[nodiscard]] int activeVoiceCount() const noexcept;
    [[nodiscard]] int voiceIndexForNote(int midiNote) const noexcept;
    [[nodiscard]] int preparedCapacity() const noexcept { return static_cast<int>(voices_.size()); }

    /** Direct access to a voice by index; audio-thread only. */
    [[nodiscard]] Voice* getVoiceAtIndex(int voiceIndex) noexcept
    {
        if (voiceIndex < 0 || voiceIndex >= static_cast<int>(voices_.size()))
            return nullptr;
        return &voices_[static_cast<std::size_t>(voiceIndex)];
    }

    /** Caps the number of concurrently playing voices. Call from the audio thread. */
    void setPolyphony(int numVoices) noexcept;

    /**
        Reserve the scratch buffer used by renderStereo(). This must run before
        the host starts calling processBlock(); renderStereo() never grows the
        buffer on the audio thread.
    */
    void prepare(int maximumExpectedSamplesPerBlock);

    void start(const Sample* sample, int midiNote, float velocity,
               const SF2Loader* sampleOwner = nullptr) noexcept;
    /** Starts every matching SF2 zone for one MIDI note without allocating. */
    void start(std::span<const Sample* const> samples, int midiNote, float velocity,
               const SF2Loader* sampleOwner = nullptr) noexcept;
    void stop(int midiNote) noexcept;
    void stopAll() noexcept;

    /**
        CC64 sustain pedal state. While held, note-offs are deferred (the
        voice keeps sounding) instead of releasing immediately; releasing the
        pedal flushes every deferred note-off. Call from the audio thread only.
    */
    void setSustainHeld(bool held) noexcept;

    /**
        CC65 legato state. While enabled and at least one key is already held,
        a new note-on retargets the currently sounding lead voice instead of
        triggering a fresh envelope. Call from the audio thread only.
    */
    void setLegatoEnabled(bool enabled) noexcept;

    /** sustainLevel is normalized: 0.0 is silence and 1.0 is unity gain. */
    void render(float* output, int numSamples, int hostSampleRate, float driveAmount, float velToDrive,
                int curveId, int filterRouting, float filterOffsetCents,
                float attackMs, float decayMs, float sustainLevel, float releaseMs,
                float pitchBendSemitones, float vibratoDepthCents) noexcept;

    /**
        Per-lane gains of the synthetic stereo spread.

        Every lane returns the same total power (left^2 + right^2) as the
        legacy dual-mono signal, and lane 0 is centred at unity in both
        channels. A zero or negative width therefore collapses all lanes to
        that centre. Non-finite widths are clamped away by the caller.
    */
    struct StereoGains
    {
        float left = 1.0f;
        float right = 1.0f;
    };

    [[nodiscard]] static StereoGains stereoGainsForVoice(std::size_t voiceIndex, float width,
                                                          float samplePan = 0.0f) noexcept;

    /**
        Render the voices into independent L/R accumulators. Each active voice
        is rendered once into a prepared scratch buffer and then summed into
        both channels with its per-lane equal-power gain. A width of zero
        reproduces the legacy mono render copied to both channels. A mono host,
        an unprepared pool, an oversized host block, or a non-finite width
        falls back to that same dual-mono path without allocating.
    */
    void renderStereo(float* outputLeft, float* outputRight, int numSamples,
                      int hostSampleRate, float driveAmount, float velToDrive,
                      int curveId, int filterRouting, float filterOffsetCents,
                      float attackMs, float decayMs, float sustainLevel, float releaseMs,
                      float pitchBendSemitones, float vibratoDepthCents,
                      float stereoWidth) noexcept;

private:
    std::vector<Voice> voices_;
    std::vector<float> stereoScratch_;
    const BandLimitedInterpolator* interpolator_ = nullptr;
    int polyphony_ = 0;
    std::uint64_t nextStartSequence_ = 0;

    bool sustainHeld_ = false;
    bool legatoEnabled_ = false;
    // Keys currently physically held down (independent of sustain pedal),
    // used to decide whether a legato retarget is possible.
    std::array<bool, 128> keyHeld_ {};
    int heldKeyCount_ = 0;
    // Notes whose note-off was deferred because the sustain pedal was held.
    std::array<bool, 128> pendingRelease_ {};
    // Index of the most recently triggered/retargeted voice, used as the
    // legato "lead voice" target for the next retarget.
    int leadVoiceIndex_ = -1;

    void releaseNote(int midiNote) noexcept;
    void startVoice(Voice& voice, const Sample* sample, int midiNote, float velocity,
                    const SF2Loader* sampleOwner) noexcept;
    void chokeExclusiveClass (std::uint8_t exclusiveClass) noexcept;
    [[nodiscard]] bool isProtectedFromStealing(std::size_t voiceIndex) const noexcept;

    [[nodiscard]] Voice* findFreeVoice() noexcept;
};

} // namespace aod
