#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "PluginProcessor.h"
#include "SF2Loader.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;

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

                if (audition.getMagnitude (0, 0, audition.getNumSamples()) > 0.0f)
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
} // namespace

TEST_CASE ("host note-on starts rendering at its MIDI sample offset", "[rt][midi]")
{
    if (! testSf2File().existsAsFile())
        SKIP ("test SF2 corpus not present on this machine");

    ProcessorFixture fixture;
    juce::AudioBuffer<float> buffer (2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, fixture.key, static_cast<juce::uint8> (100)), 127);

    fixture.processor.processBlock (buffer, midi);

    REQUIRE (magnitude (buffer, 0, 127) == Catch::Approx (0.0f).margin (1.0e-7f));
    REQUIRE (magnitude (buffer, 127, kBlockSize - 127) > 0.0f);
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
    REQUIRE (magnitude (buffer, 256, kBlockSize - 256) < 1.0e-5f);
}
