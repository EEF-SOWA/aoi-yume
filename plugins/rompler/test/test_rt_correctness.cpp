#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "PluginProcessor.h"
#include "SF2Loader.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;
constexpr int kEarlyOnsetSearchSamples = 64;
constexpr float kAudibleEpsilon = 1.0e-5f;

juce::File testSf2File()
{
    return juce::File (X10_SF2_CROSSCHECK_TESTDATA "/Dr._Mario_64_Soundfont.sf2");
}

struct ProcessorFixture
{
    aod::RomplerProcessor processor;
    int bank = 0;
    int program = 0;
    int key = -1;
    int onsetSample = -1;

    ProcessorFixture()
    {
        initialiseProcessor();

        aod::SF2Loader loader (static_cast<int> (kSampleRate));
        REQUIRE (loader.loadFile (testSf2File()));

        for (int preset = 0; preset < loader.presetCount() && key < 0; ++preset)
        {
            const auto [candidateBank, candidateProgram] = loader.presetBankProgram (preset);
            for (int candidate = 0; candidate < 128; ++candidate)
            {
                if (loader.getSample (candidateBank, candidateProgram, candidate, 100) == nullptr)
                    continue;

                processor.selectPreset (candidateBank, candidateProgram);
                configureDryImmediateEnvelope();

                juce::AudioBuffer<float> audition (2, 128);
                juce::MidiBuffer auditionMidi;
                auditionMidi.addEvent (juce::MidiMessage::noteOn (1, candidate, static_cast<juce::uint8> (100)), 0);
                processor.processBlock (audition, auditionMidi);

                for (int sample = 0; sample < kEarlyOnsetSearchSamples; ++sample)
                {
                    if (std::abs (audition.getSample (0, sample)) > kAudibleEpsilon)
                    {
                        onsetSample = sample;
                        break;
                    }
                }

                if (onsetSample >= 0)
                {
                    bank = candidateBank;
                    program = candidateProgram;
                    key = candidate;
                    break;
                }

                initialiseProcessor();
            }
        }

        REQUIRE (key >= 0);
        REQUIRE (onsetSample >= 0);
        initialiseProcessor();
        processor.selectPreset (bank, program);
        configureDryImmediateEnvelope();
    }

    ~ProcessorFixture()
    {
        processor.releaseResources();
    }

    void initialiseProcessor()
    {
        processor.setPlayConfigDetails (0, 2, kSampleRate, kBlockSize);
        processor.prepareToPlay (kSampleRate, kBlockSize);
        processor.loadSoundFont (testSf2File());
    }

    void configureDryImmediateEnvelope()
    {
        setParam (aod::ParamIDs::envAttack, 0.0f);
        setParam (aod::ParamIDs::busOsFactor, 0.0f);
        setParam (aod::ParamIDs::fxChorusMix, 0.0f);
        setParam (aod::ParamIDs::fxReverbMix, 0.0f);
        setParam (aod::ParamIDs::fxDelayMix, 0.0f);
        setParam (aod::ParamIDs::compMix, 0.0f);
    }

    void setParam (const char* id, float value)
    {
        auto* parameter = processor.getValueTreeState().getParameter (id);
        REQUIRE (parameter != nullptr);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }
};

float magnitude (const juce::AudioBuffer<float>& buffer, int start, int count)
{
    return buffer.getMagnitude (0, start, count);
}

void pumpMessageLoop (aod::RomplerProcessor& processor)
{
    // The headless test runner has no native JUCE event loop. This invokes
    // the same timer callback synchronously on its message/test thread.
    processor.drainDeferredWorkForTesting();
}

void processController (aod::RomplerProcessor& processor, int controller, int value)
{
    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, controller, value), 0);
    processor.processBlock (buffer, midi);
}

struct ParameterChangeCounter final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged (int, float) override { ++changes; }
    void parameterGestureChanged (int, bool) override {}

    int changes = 0;
};
} // namespace

TEST_CASE ("host note-on starts rendering at its MIDI sample offset", "[rt][midi]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    juce::AudioBuffer<float> reference (2, kBlockSize);
    juce::MidiBuffer referenceMidi;
    referenceMidi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 0);
    fixture.processor.processBlock (reference, referenceMidi);
    REQUIRE (std::abs (reference.getSample (0, fixture.onsetSample)) > kAudibleEpsilon);

    fixture.initialiseProcessor();
    fixture.processor.selectPreset (fixture.bank, fixture.program);
    fixture.configureDryImmediateEnvelope();

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 127);

    fixture.processor.processBlock (buffer, midi);

    REQUIRE (magnitude (buffer, 0, 127) == Catch::Approx (0.0f).margin (1.0e-7f));
    REQUIRE (std::abs (buffer.getSample (0, 127 + fixture.onsetSample)) > kAudibleEpsilon);
}

TEST_CASE ("host note-off starts release at its MIDI sample offset", "[rt][midi]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    fixture.setParam (aod::ParamIDs::envRelease, 0.0f);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 64);
    midi.addEvent (juce::MidiMessage::noteOff (1, fixture.key), 192);

    fixture.processor.processBlock (buffer, midi);

    REQUIRE (magnitude (buffer, 0, 64) == Catch::Approx (0.0f).margin (1.0e-7f));
    REQUIRE (magnitude (buffer, 64, 128) > 0.0f);
    REQUIRE (magnitude (buffer, 192, kBlockSize - 192) < kAudibleEpsilon);
}

TEST_CASE ("processor keeps 128-voice MIDI lifecycle sample-accurate", "[rt][midi][voice]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    fixture.setParam (aod::ParamIDs::polyLimit, 128.0f);
    fixture.setParam (aod::ParamIDs::envRelease, 0.0f);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 96);
    midi.addEvent (juce::MidiMessage::noteOff (1, fixture.key), 224);
    fixture.processor.processBlock (buffer, midi);

    REQUIRE (magnitude (buffer, 0, 96) == Catch::Approx (0.0f).margin (1.0e-7f));
    REQUIRE (magnitude (buffer, 96, 128) > kAudibleEpsilon);
    REQUIRE (magnitude (buffer, 224, kBlockSize - 224) < kAudibleEpsilon);

    // The immediately following note-on must allocate a retired slot rather
    // than find an old mapping that remains live after the zero-time release.
    buffer.clear();
    midi.clear();
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 64);
    fixture.processor.processBlock (buffer, midi);
    REQUIRE (magnitude (buffer, 0, 64) == Catch::Approx (0.0f).margin (1.0e-7f));
    REQUIRE (magnitude (buffer, 64, kBlockSize - 64) > kAudibleEpsilon);
}

TEST_CASE ("APVTS sustain percentage is normalized before voice rendering", "[rt][envelope]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    fixture.setParam (aod::ParamIDs::envAttack, 0.0f);
    fixture.setParam (aod::ParamIDs::envDecay, 5.0f);
    fixture.setParam (aod::ParamIDs::envSustain, 100.0f);
    juce::AudioBuffer<float> full (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 0);
    fixture.processor.processBlock (full, midi);
    full.clear();
    midi.clear();
    fixture.processor.processBlock (full, midi);
    const float fullLevel = magnitude (full, 0, kBlockSize);
    REQUIRE (fullLevel > kAudibleEpsilon);

    fixture.initialiseProcessor();
    fixture.processor.selectPreset (fixture.bank, fixture.program);
    fixture.configureDryImmediateEnvelope();
    fixture.setParam (aod::ParamIDs::envDecay, 5.0f);
    fixture.setParam (aod::ParamIDs::envSustain, 50.0f);
    juce::AudioBuffer<float> half (2, kBlockSize);
    midi.clear();
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 0);
    fixture.processor.processBlock (half, midi);
    half.clear();
    midi.clear();
    fixture.processor.processBlock (half, midi);
    const float halfLevel = magnitude (half, 0, kBlockSize);

    // The post-drive Tanh makes an exact 0.5 amplitude comparison invalid,
    // but 50% sustain must be materially below 100%, not clamped to unity.
    REQUIRE (halfLevel > fullLevel * 0.35f);
    REQUIRE (halfLevel < fullLevel * 0.9f);
}

TEST_CASE ("UI queue drains and recovers while no SoundFont is active", "[rt][midi]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    fixture.setParam (aod::ParamIDs::envRelease, 0.0f);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 0);
    fixture.processor.processBlock (buffer, midi);
    const float soundingPeak = magnitude (buffer, 0, kBlockSize);
    REQUIRE (soundingPeak > kAudibleEpsilon);

    fixture.processor.removeBank (fixture.processor.getActiveBankSlot());
    fixture.processor.postNote (fixture.key, false, 0);
    fixture.processor.postNote (fixture.key, true, 100);
    midi.clear();
    fixture.processor.processBlock (buffer, midi);

    fixture.processor.loadSoundFont (testSf2File());
    fixture.processor.selectPreset (fixture.bank, fixture.program);
    fixture.processor.processBlock (buffer, midi);
    REQUIRE (magnitude (buffer, 0, kBlockSize) < soundingPeak * 0.1f);

    fixture.processor.removeBank (fixture.processor.getActiveBankSlot());
    for (int event = 0; event < 256; ++event)
        fixture.processor.postNote (fixture.key, true, 100);
    fixture.processor.postNote (fixture.key, false, 0);
    fixture.processor.processBlock (buffer, midi);
    REQUIRE (fixture.processor.consumeUiNoteQueueOverflow());
}

TEST_CASE ("CC filter controls update DSP before their host mirrors", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    auto& state = fixture.processor.getValueTreeState();
    auto* filterOffset = state.getParameter (aod::ParamIDs::voiceFilterOffset);
    auto* busCutoff = state.getParameter (aod::ParamIDs::busFilterCutoff);
    REQUIRE (filterOffset != nullptr);
    REQUIRE (busCutoff != nullptr);

    const auto previousFilterOffset = filterOffset->getValue();
    const auto previousBusCutoff = busCutoff->getValue();
    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 71, 127), 0);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, 0), 0);

    fixture.processor.processBlock (buffer, midi);

    REQUIRE (fixture.processor.getRealtimeFilterOffsetForTesting() == Catch::Approx (4800.0f));
    REQUIRE (fixture.processor.getRealtimeBusCutoffForTesting() == Catch::Approx (20.0f));
    REQUIRE (filterOffset->getValue() == Catch::Approx (previousFilterOffset));
    REQUIRE (busCutoff->getValue() == Catch::Approx (previousBusCutoff));

    pumpMessageLoop (fixture.processor);

    REQUIRE (filterOffset->getValue() == Catch::Approx (1.0f));
    REQUIRE (busCutoff->getValue() == Catch::Approx (0.0f));

}

TEST_CASE ("rapid CC filter updates mirror only the latest value", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    auto* filterOffset = fixture.processor.getValueTreeState().getParameter (aod::ParamIDs::voiceFilterOffset);
    REQUIRE (filterOffset != nullptr);

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 71, 16), 0);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 71, 112), 1);
    fixture.processor.processBlock (buffer, midi);

    REQUIRE (fixture.processor.getRealtimeFilterOffsetForTesting()
             == Catch::Approx (filterOffset->convertFrom0to1 (112.0f / 127.0f)));
    REQUIRE (filterOffset->getValue() != Catch::Approx (112.0f / 127.0f));

    pumpMessageLoop (fixture.processor);

    const auto expectedNormalized = filterOffset->convertTo0to1 (
        filterOffset->convertFrom0to1 (112.0f / 127.0f));
    REQUIRE (filterOffset->getValue() == Catch::Approx (expectedNormalized));
}

TEST_CASE ("CC handoff retains an update published while its prior mirror is in flight", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    const auto verifyController = [&] (int controller, const char* parameterId, int firstCc, int latestCc,
                                       float (aod::RomplerProcessor::*realtimeValue)() const noexcept)
    {
        auto* parameter = fixture.processor.getValueTreeState().getParameter (parameterId);
        REQUIRE (parameter != nullptr);

        processController (fixture.processor, controller, firstCc);
        bool publishedLatest = false;
        fixture.processor.setBeforeControllerMirrorForTesting ([&]
        {
            if (! publishedLatest)
            {
                publishedLatest = true;
                processController (fixture.processor, controller, latestCc);
            }
        });
        fixture.processor.drainDeferredWorkForTesting();
        fixture.processor.setBeforeControllerMirrorForTesting ({ });
        fixture.processor.drainDeferredWorkForTesting();

        const auto expected = parameter->convertTo0to1 (
            parameter->convertFrom0to1 (latestCc / 127.0f));
        REQUIRE (publishedLatest);
        REQUIRE (parameter->getValue() == Catch::Approx (expected));
        REQUIRE ((fixture.processor.*realtimeValue)()
                 == Catch::Approx (parameter->convertFrom0to1 (expected)));
    };

    verifyController (71, aod::ParamIDs::voiceFilterOffset, 16, 112,
                      &aod::RomplerProcessor::getRealtimeFilterOffsetForTesting);
    verifyController (74, aod::ParamIDs::busFilterCutoff, 112, 16,
                      &aod::RomplerProcessor::getRealtimeBusCutoffForTesting);
}

TEST_CASE ("CC handoff mirrors the latest controller once across consecutive timer drains", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    const auto verifyController = [&] (int controller, const char* parameterId, int firstCc, int latestCc)
    {
        auto* parameter = fixture.processor.getValueTreeState().getParameter (parameterId);
        REQUIRE (parameter != nullptr);

        processController (fixture.processor, controller, firstCc);
        ParameterChangeCounter counter;
        parameter->addListener (&counter);

        bool publishedLatest = false;
        fixture.processor.setBeforeControllerMirrorForTesting ([&]
        {
            if (! publishedLatest)
            {
                publishedLatest = true;
                processController (fixture.processor, controller, latestCc);
            }
        });
        fixture.processor.drainDeferredWorkForTesting();
        fixture.processor.setBeforeControllerMirrorForTesting ({ });
        fixture.processor.drainDeferredWorkForTesting();
        parameter->removeListener (&counter);

        const auto expected = parameter->convertTo0to1 (
            parameter->convertFrom0to1 (latestCc / 127.0f));
        REQUIRE (publishedLatest);
        REQUIRE (counter.changes == 1);
        REQUIRE (parameter->getValue() == Catch::Approx (expected));
    };

    verifyController (71, aod::ParamIDs::voiceFilterOffset, 16, 112);
    verifyController (74, aod::ParamIDs::busFilterCutoff, 112, 16);
}

TEST_CASE ("CC captured before its deferred mirror deliberately supersedes intervening host automation", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    auto* filterOffset = fixture.processor.getValueTreeState().getParameter (aod::ParamIDs::voiceFilterOffset);
    REQUIRE (filterOffset != nullptr);

    // Automation already visible when the CC arrives is superseded by that CC.
    filterOffset->setValueNotifyingHost (0.25f);
    processController (fixture.processor, 71, 127);
    // Automation between capture and the message-thread mirror is also
    // deliberately superseded: APVTS has no public atomic CAS for this race.
    filterOffset->setValueNotifyingHost (0.25f);
    pumpMessageLoop (fixture.processor);

    REQUIRE (filterOffset->getValue() == Catch::Approx (1.0f));
}

TEST_CASE ("unstable controller snapshots yield to latency and quick-slot work before converging", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    auto* filterOffset = fixture.processor.getValueTreeState().getParameter (aod::ParamIDs::voiceFilterOffset);
    REQUIRE (filterOffset != nullptr);

    processController (fixture.processor, 71, 16);
    fixture.processor.requestQuickSlot (3);
    int quickSlot = 0;
    fixture.processor.onQuickSlotRequested = [&] (int slot) { quickSlot = slot; };

    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    const int latencyBefore = fixture.processor.getLatencySamples();
    fixture.setParam (aod::ParamIDs::busOsFactor, 3.0f);
    fixture.processor.processBlock (buffer, midi);

    int unstablePublishes = 0;
    fixture.processor.setBeforeControllerMirrorForTesting ([&]
    {
        ++unstablePublishes;
        processController (fixture.processor, 71, 32 + unstablePublishes);
    });
    fixture.processor.drainDeferredWorkForTesting();
    fixture.processor.setBeforeControllerMirrorForTesting ({ });

    REQUIRE (unstablePublishes > 0);
    REQUIRE (quickSlot == 3);
    REQUIRE (fixture.processor.getLatencySamples() != latencyBefore);

    fixture.processor.drainDeferredWorkForTesting();
    const auto expected = filterOffset->convertTo0to1 (
        filterOffset->convertFrom0to1 ((32.0f + static_cast<float> (unstablePublishes)) / 127.0f));
    REQUIRE (filterOffset->getValue() == Catch::Approx (expected));
}

TEST_CASE ("oversampling latency waits for the async host update", "[rt][handoff]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    fixture.processor.processBlock (buffer, midi);
    const int latencyBeforeBlock = fixture.processor.getLatencySamples();
    fixture.setParam (aod::ParamIDs::busOsFactor, 3.0f);
    fixture.processor.processBlock (buffer, midi);

    REQUIRE (fixture.processor.getPendingLatencyForTesting() >= 0);
    REQUIRE (fixture.processor.getLatencySamples() == latencyBeforeBlock);

    pumpMessageLoop (fixture.processor);

    REQUIRE (fixture.processor.getPendingLatencyForTesting() < 0);
    REQUIRE (fixture.processor.getLatencySamples() != latencyBeforeBlock);
}
