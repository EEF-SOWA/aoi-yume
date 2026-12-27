#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Parameters.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../../libs/sf2/test/support/Sf2Builder.h"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
void setParam (aod::RomplerProcessor& processor, const char* id, float plainValue)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (
            processor.getValueTreeState().getParameter (id)))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void setChoice (aod::RomplerProcessor& processor, const char* id, int index)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (
            processor.getValueTreeState().getParameter (id)))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (index)));
}

struct TempDirGuard
{
    juce::File dir;
    ~TempDirGuard()
    {
        if (dir.exists())
            dir.deleteRecursively();
    }
};

juce::File writeDemoSoundFont (juce::File& outDir)
{
    x10::sf2::test::Sf2Builder builder;
    builder.bankName = "Aoi Nocturne";
    builder.sampleFrames = 512;

    // Loopable saw-like waveform with enough energy to drive the real DSP & meters.
    x10::sf2::test::BuilderSample sample;
    sample.name = "NocturneWave";
    sample.start = 0;
    sample.end = 512;
    sample.loopStart = 16;
    sample.loopEnd = 496;
    sample.sampleRate = 48000;
    sample.originalPitch = 60;
    builder.samples.push_back (sample);

    x10::sf2::test::BuilderInstrument inst;
    inst.name = "NocturneInst";
    // sampleModes = 1 (continuous loop) + sampleID = 0.
    inst.zones.push_back (x10::sf2::test::BuilderZone { { { 54, 1 }, { 53, 0 } } });
    builder.instruments.push_back (inst);

    const std::vector<const char*> names = {
        "Aoi Grand",
        "Moonlit EP",
        "Celadon Bell",
        "Indigo Pad",
        "Silk Strings",
        "Glass Harp",
        "Koto Pluck",
        "Velvet Brass",
        "Warm Choir",
        "Nocturne Organ",
        "Amber Lead",
        "Deep Sub Bass"
    };

    for (std::size_t i = 0; i < names.size(); ++i)
    {
        x10::sf2::test::BuilderPreset preset;
        preset.name = names[i];
        preset.bank = 0;
        preset.program = static_cast<std::uint16_t> (i);
        preset.zones.push_back (x10::sf2::test::BuilderZone { { { 41, 0 } } });
        builder.presets.push_back (std::move (preset));
    }

    const auto bytes = builder.build();
    outDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                 .getChildFile ("aoi_yume_demo_sf2_" + juce::Uuid().toString());
    outDir.createDirectory();
    const auto file = outDir.getChildFile ("Aoi_Nocturne.sf2");
    file.replaceWithData (bytes.data(), bytes.size());
    return file;
}
} // namespace

/**
    Headless UI snapshot tool.

    Creates the real RomplerEditor without a host window, gives it a few timer
    ticks so the peak meter and any async state settle, then renders the
    component into an Image and writes it as a PNG.

    Usage:
        ui_shot [--demo] <output.png> [width height [focus-order]]
*/
int main (int argc, char* argv[])
{
    bool demoMode = false;
    std::vector<const char*> args;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--demo")
            demoMode = true;
        else
            args.push_back (argv[i]);
    }

    if (args.size() != 1 && args.size() != 3 && args.size() != 4)
    {
        std::cerr << "usage: ui_shot [--demo] <output.png> [width height [focus-order]]\n";
        return 2;
    }

    int requestedWidth = 0;
    int requestedHeight = 0;
    if (args.size() == 3 || args.size() == 4)
    {
        requestedWidth = juce::String (args[1]).getIntValue();
        requestedHeight = juce::String (args[2]).getIntValue();
        if (requestedWidth <= 0 || requestedHeight <= 0)
        {
            std::cerr << "width and height must be positive\n";
            return 2;
        }
    }

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    aod::RomplerProcessor processor;
    processor.setPlayConfigDetails (0, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    TempDirGuard demoDirGuard;
    if (demoMode)
    {
        const auto tempDemoSf2 = writeDemoSoundFont (demoDirGuard.dir);
        processor.loadSoundFont (tempDemoSf2);
        processor.selectPreset (0, 1); // Moonlit EP

        // Musical Character-style patch so active amber/celadon arcs & meters read live.
        setParam (processor, aod::ParamIDs::voiceDrive, 34.0f);
        setChoice (processor, aod::ParamIDs::voiceCurve, 1); // Tube
        setParam (processor, aod::ParamIDs::voiceVelToDrive, 28.0f);
        setParam (processor, aod::ParamIDs::voiceFilterOffset, -420.0f);
        setParam (processor, aod::ParamIDs::busTapeDrive, 26.0f);
        setParam (processor, aod::ParamIDs::busFold, 12.0f);
        setParam (processor, aod::ParamIDs::busFilterCutoff, 8600.0f);
        setParam (processor, aod::ParamIDs::busFilterResonance, 22.0f);
        setParam (processor, aod::ParamIDs::outTrim, 0.0f);
        setParam (processor, aod::ParamIDs::compThreshold, -24.0f);
        setParam (processor, aod::ParamIDs::compRatio, 4.0f);
        setParam (processor, aod::ParamIDs::compAttack, 12.0f);
        setParam (processor, aod::ParamIDs::compRelease, 180.0f);
        setParam (processor, aod::ParamIDs::compMakeup, 2.5f);
        setParam (processor, aod::ParamIDs::compMix, 42.0f);
        setParam (processor, aod::ParamIDs::envAttack, 14.0f);
        setParam (processor, aod::ParamIDs::envDecay, 42.0f);
        setParam (processor, aod::ParamIDs::envSustain, 72.0f);
        setParam (processor, aod::ParamIDs::envRelease, 48.0f);
        setParam (processor, aod::ParamIDs::fxChorusRate, 0.85f);
        setParam (processor, aod::ParamIDs::fxChorusDepth, 26.0f);
        setParam (processor, aod::ParamIDs::fxChorusMix, 18.0f);
        setParam (processor, aod::ParamIDs::fxReverbRoom, 44.0f);
        setParam (processor, aod::ParamIDs::fxReverbDamp, 48.0f);
        setParam (processor, aod::ParamIDs::fxReverbMix, 20.0f);
        setParam (processor, aod::ParamIDs::fxDelayFeedback, 42.0f);
        setParam (processor, aod::ParamIDs::fxDelayMix, 16.0f);

        // Sound a C-minor-9 chord through the real DSP so keys & meters illuminate live.
        for (const int note : { 48, 55, 58, 62, 63 })
            processor.postNote (note, true, 108);

        juce::AudioBuffer<float> audio (2, 512);
        juce::MidiBuffer midi;
        for (int block = 0; block < 10; ++block)
        {
            audio.clear();
            processor.processBlock (audio, midi);
        }
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr)
    {
        std::cerr << "createEditor returned null\n";
        return 1;
    }

    if (demoMode)
    {
        if (auto* romplerEditor = dynamic_cast<aod::RomplerEditor*> (editor.get()))
        {
            auto doc = processor.capturePreset();
            doc.name = "Aoi Character";
            romplerEditor->setPresetHeaderDocument (doc);
        }
    }

    if (requestedWidth > 0 && requestedHeight > 0)
        editor->setSize (requestedWidth, requestedHeight);

    // Optional focus target: ui_shot [--demo] <out.png> [w h] [focus-order-index].
    // Focus has to be granted after the layout settles, and only onto a
    // component that is showing inside a live peer.
    if (args.size() == 4)
    {
        editor->addToDesktop (juce::ComponentPeer::windowIsTemporary);
        editor->setVisible (true);

        const int order = juce::String (args[3]).getIntValue();
        const auto traversable = editor->createFocusTraverser();
        if (traversable != nullptr)
            for (auto* c = traversable->getDefaultComponent (editor.get()); c != nullptr;
                 c = traversable->getNextComponent (c))
                if (c->getWantsKeyboardFocus() && c->getExplicitFocusOrder() == order)
                {
                    c->grabKeyboardFocus();
                    if (! c->hasKeyboardFocus (true))
                        std::cerr << "warning: focus order " << order << " did not take\n";
                }
    }

    // Pull settled meter, active-note, and display state synchronously from the processor.
    if (auto* romplerEditor = dynamic_cast<aod::RomplerEditor*> (editor.get()))
        romplerEditor->syncFromProcessor();

    const auto bounds = editor->getBounds();
    const int w = juce::jmax (1, bounds.getWidth());
    const int h = juce::jmax (1, bounds.getHeight());

    juce::Image snapshot (juce::Image::ARGB, w, h, true);
    juce::Graphics g (snapshot);
    g.setColour (juce::Colours::black);
    g.fillAll();
    editor->paintEntireComponent (g, false);

    const juce::File outFile (juce::File::getCurrentWorkingDirectory().getChildFile (args[0]));
    juce::PNGImageFormat png;
    juce::FileOutputStream stream (outFile);
    if (! stream.openedOk())
    {
        std::cerr << "cannot open output: " << outFile.getFullPathName() << "\n";
        return 1;
    }

    // JUCE FileOutputStream appends to an existing file by default; truncate so
    // re-running ui_shot against the same path replaces the PNG cleanly.
    stream.setPosition (0);
    stream.truncate();

    if (! png.writeImageToStream (snapshot, stream))
    {
        std::cerr << "PNG write failed\n";
        return 1;
    }

    std::cout << "wrote " << outFile.getFullPathName()
              << " (" << w << "x" << h << ")\n";
    return 0;
}
