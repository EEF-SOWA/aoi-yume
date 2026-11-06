#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "PresetLibrary.h"
#include "PresetStorage.h"
#include "support/Sf2Builder.h"
#include "x10/sf2/Generators.h"

// These cases write their own small bank with Sf2Builder, so they run on a
// fresh clone where the local SoundFont corpus is absent. Each one pins a
// behaviour that was found broken in review.

namespace
{
using namespace x10::sf2::test;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;

juce::File scratchDirectory (const juce::String& name)
{
    auto directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("aoi-yume-" + name + "-" + juce::Uuid().toString());
    REQUIRE (directory.createDirectory().wasOk());
    return directory;
}

juce::File writeBank (const Sf2Builder& builder, const juce::String& name = "bank")
{
    const auto bytes = builder.build();
    const auto file = scratchDirectory (name).getChildFile (name + ".sf2");
    REQUIRE (file.replaceWithData (bytes.data(), bytes.size()));
    return file;
}

/** A 48 kHz bank: one looped zone (sample mode 1), one preset per program. */
Sf2Builder loopedBank (std::vector<std::uint16_t> programs = { 0 })
{
    Sf2Builder builder;
    builder.sampleFrames = 9600;
    BuilderSample sample;
    sample.end = 9600;
    sample.loopStart = 200;
    sample.loopEnd = 9500;
    sample.sampleRate = 48000;
    builder.samples = { sample };
    BuilderInstrument instrument;
    instrument.zones.push_back (BuilderZone { { { x10::sf2::genSampleModes, 1 }, { x10::sf2::genSampleID, 0 } } });
    builder.instruments = { instrument };
    for (const auto program : programs)
    {
        BuilderPreset preset;
        preset.name = "P" + std::to_string (program);
        preset.program = program;
        preset.zones.push_back (BuilderZone { { { x10::sf2::genInstrument, 0 } } });
        builder.presets.push_back (preset);
    }
    return builder;
}

void prepare (aod::RomplerProcessor& processor)
{
    processor.setPlayConfigDetails (0, 2, kRate, kBlock);
    processor.prepareToPlay (kRate, kBlock);
}

void renderBlocks (aod::RomplerProcessor& processor, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, int blocks)
{
    for (int block = 0; block < blocks; ++block)
    {
        processor.processBlock (buffer, midi);
        midi.clear();
    }
}

juce::MidiMessage noteOn (int note)
{
    return juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (100));
}

/** RMS over 40 blocks once 40 blocks have settled, with @p setup sent before the note. */
double steadyRms (aod::RomplerProcessor& processor, const std::vector<juce::MidiMessage>& setup)
{
    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    for (const auto& message : setup)
        midi.addEvent (message, 0);
    midi.addEvent (noteOn (60), 0);
    renderBlocks (processor, buffer, midi, 40);

    double sum = 0.0;
    for (int block = 0; block < 40; ++block)
    {
        processor.processBlock (buffer, midi);
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < kBlock; ++i)
            {
                const auto value = static_cast<double> (buffer.getSample (channel, i));
                sum += value * value;
            }
    }
    return std::sqrt (sum / (40.0 * 2.0 * kBlock));
}

void setParameter (aod::RomplerProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.getValueTreeState().getParameter (id);
    REQUIRE (parameter != nullptr);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

/** Renders one voice at 48 kHz with every knob at rest except the release. */
std::vector<float> renderVoice (aod::Voice& voice, int samples, float releaseMs)
{
    std::vector<float> out (static_cast<std::size_t> (samples), 0.0f);
    for (int done = 0; done < samples; done += kBlock)
        voice.render (out.data() + done, std::min (kBlock, samples - done), 48000, 0.0f, 0.0f, 0, 0, 0.0f,
                      0.0f, 0.0f, 1.0f, releaseMs, 0.0f, 0.0f, aod::BandLimitedInterpolator::shared());
    return out;
}
} // namespace

TEST_CASE ("a host restart keeps the loaded SoundFont", "[processor][bank]")
{
    const auto file = writeBank (loopedBank());
    aod::RomplerProcessor processor;
    prepare (processor);
    REQUIRE (processor.loadSoundFont (file));

    processor.releaseResources();
    prepare (processor);
    processor.drainDeferredWorkForTesting();
    REQUIRE (processor.isBankLoaded());

    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    midi.addEvent (noteOn (60), 0);
    renderBlocks (processor, buffer, midi, 4);
    REQUIRE (buffer.getMagnitude (0, kBlock) > 0.0f);
}

TEST_CASE ("a saved session restores the selected preset and keeps a missing file's path", "[processor][state]")
{
    const auto file = writeBank (loopedBank ({ 0, 5 }));
    juce::MemoryBlock blob;
    {
        aod::RomplerProcessor processor;
        prepare (processor);
        REQUIRE (processor.loadSoundFont (file));
        processor.selectPreset (0, 5);
        processor.getStateInformation (blob);
    }

    aod::RomplerProcessor restored;
    prepare (restored);
    restored.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
    REQUIRE (restored.getCurrentBankProgram().second == 5);

    // The drive with the bank is away: the link must survive a save.
    REQUIRE (file.deleteFile());
    aod::RomplerProcessor offline;
    prepare (offline);
    offline.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
    REQUIRE_FALSE (offline.isBankLoaded());
    REQUIRE (offline.getBankPath() == file.getFullPathName());
}

TEST_CASE ("a continuous loop keeps sounding through the release", "[dsp][voice][loop]")
{
    std::vector<float> pcm (4800);
    for (std::size_t i = 0; i < pcm.size(); ++i)
        pcm[i] = 0.8f * std::sin (2.0f * juce::MathConstants<float>::pi * 480.0f * static_cast<float> (i) / 48000.0f);
    aod::Sample sample;
    sample.data = pcm;
    sample.loopStart = 400;
    sample.loopEnd = 4700;
    sample.loopEnabled = true;
    sample.loopInRelease = true; // SoundFont sample mode 1

    aod::Voice voice;
    voice.start (&sample, 60, 1.0f);
    static_cast<void> (renderVoice (voice, 9600, 2000.0f));
    voice.stop();
    const auto tail = renderVoice (voice, 9600, 2000.0f);

    // 0.1 s into a 2 s release the fade has barely begun. A voice that stopped
    // looping would be parked on the sample's last frame and read flat.
    const auto from = tail.begin() + 4800;
    const float peakToPeak = *std::max_element (from, tail.end()) - *std::min_element (from, tail.end());
    REQUIRE (peakToPeak > 0.5f);
}

TEST_CASE ("CC10 at centre leaves the level alone", "[processor][midi]")
{
    const auto file = writeBank (loopedBank());
    aod::RomplerProcessor plain, centred;
    prepare (plain);
    prepare (centred);
    REQUIRE (plain.loadSoundFont (file));
    REQUIRE (centred.loadSoundFont (file));

    const double reference = steadyRms (plain, {});
    const double withCc = steadyRms (centred, { juce::MidiMessage::controllerEvent (1, 10, 64) });
    REQUIRE (reference > 0.0);
    REQUIRE (std::abs (20.0 * std::log10 (withCc / reference)) < 0.1);
}

TEST_CASE ("Drive adds saturation instead of attenuating", "[processor][drive]")
{
    const auto file = writeBank (loopedBank());
    aod::RomplerProcessor dry;
    prepare (dry);
    REQUIRE (dry.loadSoundFont (file));
    const double reference = steadyRms (dry, {});
    REQUIRE (reference > 0.0);

    for (const float percent : { 12.0f, 50.0f, 100.0f })
    {
        aod::RomplerProcessor driven;
        prepare (driven);
        REQUIRE (driven.loadSoundFont (file));
        setParameter (driven, aod::ParamIDs::voiceDrive, percent);
        const double changeDb = 20.0 * std::log10 (steadyRms (driven, {}) / reference);
        CAPTURE (percent, changeDb);
        REQUIRE (changeDb > -3.0);
    }
}

TEST_CASE ("Save As never overwrites a preset that differs only by case", "[preset][library]")
{
    const auto root = scratchDirectory ("library");
    aod::PresetLibrary library (root, root.getChildFile ("no-factory"));
    juce::String first, second;
    REQUIRE (library.saveAs ({}, "pad", first) == aod::LibraryStatus::ok);
    REQUIRE (library.saveAs ({}, "Pad", second) == aod::LibraryStatus::ok);
    REQUIRE (library.entries().size() == 2);
    REQUIRE (library.findByUuid (first) != nullptr);
    REQUIRE (library.findByUuid (second) != nullptr);
    root.deleteRecursively();
}

TEST_CASE ("legato survives a second prepare", "[processor][legato]")
{
    const auto file = writeBank (loopedBank());
    aod::RomplerProcessor processor;
    prepare (processor);
    REQUIRE (processor.loadSoundFont (file));
    setParameter (processor, aod::ParamIDs::voiceLegato, 1.0f);
    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    renderBlocks (processor, buffer, midi, 1);
    REQUIRE (processor.isLegatoEnabled());

    prepare (processor); // a buffer-size change: new voice pool, same parameters
    processor.drainDeferredWorkForTesting();
    midi.addEvent (noteOn (60), 0);
    renderBlocks (processor, buffer, midi, 1);
    midi.addEvent (noteOn (62), 0);
    renderBlocks (processor, buffer, midi, 1);
    REQUIRE (processor.getActiveVoiceCountForTesting() == 1);
}

TEST_CASE ("a note-off while no bank is loaded still releases the note", "[processor][bank]")
{
    const auto missing = writeBank (loopedBank());
    juce::MemoryBlock session;
    {
        aod::RomplerProcessor saved;
        prepare (saved);
        REQUIRE (saved.loadSoundFont (missing));
        saved.getStateInformation (session);
    }
    REQUIRE (missing.deleteFile());

    const auto file = writeBank (loopedBank(), "other");
    aod::RomplerProcessor processor;
    prepare (processor);
    REQUIRE (processor.loadSoundFont (file));
    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    midi.addEvent (noteOn (60), 0);
    renderBlocks (processor, buffer, midi, 2);

    // The host restores a session whose bank is gone while the note sounds.
    processor.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    REQUIRE_FALSE (processor.isBankLoaded());
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    renderBlocks (processor, buffer, midi, 2);
    REQUIRE (processor.loadSoundFont (file));
    renderBlocks (processor, buffer, midi, 100); // about a second, past any release
    REQUIRE (processor.getActiveVoiceCountForTesting() == 0);
}

TEST_CASE ("a zone with a corrupt sample rate is skipped instead of throwing", "[sf2][load]")
{
    auto builder = loopedBank();
    builder.samples[0].sampleRate = 0;
    const auto loader = aod::SF2Loader::loadCached (writeBank (builder), 48000);
    REQUIRE (loader != nullptr);
    REQUIRE (loader->getSample (0, 0, 60, 100) == nullptr);
}

TEST_CASE ("applying a preset reports a SoundFont that failed to load", "[processor][preset]")
{
    const auto good = writeBank (loopedBank());
    const auto bad = scratchDirectory ("bad").getChildFile ("broken.sf2");
    REQUIRE (bad.replaceWithText ("not a soundfont"));
    aod::RomplerProcessor processor;
    prepare (processor);
    REQUIRE (processor.loadSoundFont (good));
    REQUIRE (processor.applyPreset ({}, bad) == aod::RomplerProcessor::ApplyStatus::soundFontLoadFailed);
    REQUIRE (processor.isBankLoaded()); // the previous bank stays
}

TEST_CASE ("keynum and velocity generators pin what the zone plays, not when it plays", "[sf2][load]")
{
    auto builder = loopedBank();
    builder.instruments[0].zones[0].generators = { { x10::sf2::genKeyRange, rangeAmount (36, 36) },
                                                   { x10::sf2::genKeynum, 60 },
                                                   { x10::sf2::genVelocity, 100 },
                                                   { x10::sf2::genSampleModes, 1 },
                                                   { x10::sf2::genSampleID, 0 } };
    aod::SF2Loader loader (48000);
    REQUIRE (loader.loadFile (writeBank (builder)));
    const auto* sample = loader.getSample (0, 0, 36, 64);
    REQUIRE (sample != nullptr);
    REQUIRE (sample->keyOverride == 60);
    REQUIRE (sample->velocityOverride == 100);

    // The voice then sounds key 60 at velocity 100 whatever was played.
    aod::Sample reference = *sample;
    reference.keyOverride = -1;
    reference.velocityOverride = -1;
    aod::Voice pinned, plain;
    pinned.start (sample, 36, 64.0f / 127.0f);
    plain.start (&reference, 60, 100.0f / 127.0f);
    const auto a = renderVoice (pinned, kBlock, 0.0f);
    const auto b = renderVoice (plain, kBlock, 0.0f);
    REQUIRE (std::equal (a.begin(), a.end(), b.begin()));
}

TEST_CASE ("the zone decay is linear in dB", "[dsp][voice][envelope]")
{
    const std::vector<float> pcm (48000 * 3, 0.5f);
    aod::Sample sample;
    sample.data = pcm;
    sample.volumeEnvelope.decaySeconds = 2.0f;
    sample.volumeEnvelope.sustainLevel = 1.0e-5f; // -100 dB: the format's full fall

    aod::Voice voice;
    voice.start (&sample, 60, 1.0f);
    const auto out = renderVoice (voice, 48000 + kBlock, 0.0f);
    const double start = std::abs (static_cast<double> (out[200]));
    const double oneSecondLater = std::abs (static_cast<double> (out[48000 + 200]));
    const double fallDb = 20.0 * std::log10 (oneSecondLater / start);
    // A 100 dB fall over 2 s passes -50 dB after one second.
    REQUIRE (fallDb == Catch::Approx (-50.0).margin (2.0));
}

TEST_CASE ("zones that play the same recording share its decoded audio", "[sf2][load]")
{
    auto builder = loopedBank();
    builder.instruments[0].zones.clear();
    for (std::uint8_t key = 0; key < 100; ++key)
        builder.instruments[0].zones.push_back (BuilderZone { { { x10::sf2::genKeyRange, rangeAmount (key, key) },
                                                                { x10::sf2::genSampleModes, 1 },
                                                                { x10::sf2::genSampleID, 0 } } });
    aod::SF2Loader loader (48000);
    REQUIRE (loader.loadFile (writeBank (builder)));
    REQUIRE (loader.getSample (0, 0, 42, 100) != nullptr);
    REQUIRE (loader.sampleStorageBytes() < 2u * 9600u * sizeof (float));
}

TEST_CASE ("preset files are plain JSON", "[preset][storage]")
{
    const auto file = scratchDirectory ("json").getChildFile ("x.eonpreset");
    REQUIRE (aod::PresetStorage::writeAtomically ({}, file) == aod::PresetStorage::WriteStatus::ok);
    juce::MemoryBlock bytes;
    REQUIRE (file.loadFileAsData (bytes));
    REQUIRE (bytes.getSize() > 0);
    REQUIRE (static_cast<char> (bytes[bytes.getSize() - 1]) == '}');
    REQUIRE (aod::PresetStorage::readFile (file).status == aod::PresetStorage::ParseStatus::ok);
}

TEST_CASE ("the on-screen keyboard releases the key it pressed", "[ui][keyboard]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    aod::Keyboard keyboard;
    keyboard.setSize (600, 80);
    keyboard.setKeyRange (36, 48);
    std::vector<std::pair<int, bool>> events;
    keyboard.setNoteCallback ([&events] (int note, bool on) { events.emplace_back (note, on); });

    const auto eventAt = [&keyboard] (float x, float y)
    {
        const juce::Point<float> position (x, y);
        const auto when = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), position, juce::ModifierKeys(),
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &keyboard, &keyboard, when, position, when, 1, true);
    };
    keyboard.mouseDown (eventAt (20.0f, 70.0f));
    keyboard.mouseUp (eventAt (20.0f, 200.0f)); // dragged off the keybed before letting go
    REQUIRE (events.size() == 2);
    REQUIRE (events[0].second);
    REQUIRE_FALSE (events[1].second);
    REQUIRE (events[0].first == events[1].first);
    REQUIRE_FALSE (keyboard.isNoteLit (events[0].first));
}
