#include "PluginProcessor.h"

#include <array>
#include <cmath>
#include "PluginEditor.h"

#include <juce_core/juce_core.h>

#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#endif

namespace aod
{

RomplerProcessor::RomplerProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_ (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    setLatencySamples (0);
}

void RomplerProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    sampleRate_ = sampleRate;
    voicePool_ = std::make_unique<VoicePool>();

    // Surface the bundled SoundFont so the plugin starts usable without a
    // manual Load step when the packaged font is present.
    loadBundledSoundFont();

    busProcessor_.prepare (sampleRate, maximumExpectedSamplesPerBlock, getTotalNumOutputChannels());
    dynamicsProcessor_.prepare (sampleRate, maximumExpectedSamplesPerBlock, getTotalNumOutputChannels());
    fxProcessor_.prepare (sampleRate, maximumExpectedSamplesPerBlock, getTotalNumOutputChannels());

    // The oversampling factor is fixed for this prepareToPlay session; see
    // BusProcessor::process for why it cannot change mid-stream without a
    // message-thread call. setLatencySamples() itself is safe to call here —
    // this runs before the host starts pumping audio through processBlock.
    const auto osFactorParam = apvts_.getRawParameterValue (ParamIDs::busOsFactor);
    cachedOsFactorIndex_ = osFactorParam ? static_cast<int> (osFactorParam->load()) : 2;
    setLatencySamples (busProcessor_.getLatencySamples (cachedOsFactorIndex_));
}

void RomplerProcessor::releaseResources()
{
    // The audio thread is guaranteed stopped here, so it is safe to retire
    // all loaders: processBlock() can no longer read activeLoader_.
    activeLoader_.store (nullptr, std::memory_order_relaxed);

    for (auto& slot : sf2Loaders_)
    {
        if (slot)
            retiredLoaders_.push_back (std::move (slot));
    }

    bundledFontLoaded_ = false;
    voicePool_.reset();
    dynamicsProcessor_.reset();
}

bool RomplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    const auto output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::mono()
        || output == juce::AudioChannelSet::stereo();
}

void RomplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    buffer.clear();

    // Sync the oversampling factor at the block boundary, before any early
    // return: the reported latency must track the parameter even while no
    // SoundFont is loaded, so the host never sees a stale PDC figure when a
    // font appears mid-session. The BusProcessor keeps all four oversamplers
    // prepared, so switching here never allocates; only the reported latency
    // moves, and setLatencySamples() itself no-ops while the value is
    // unchanged, so the host is notified exactly once per real factor change.
    {
        const auto osFactorParam = apvts_.getRawParameterValue (ParamIDs::busOsFactor);
        const int requestedOsIndex = osFactorParam ? static_cast<int> (osFactorParam->load()) : cachedOsFactorIndex_;
        if (requestedOsIndex != cachedOsFactorIndex_)
        {
            cachedOsFactorIndex_ = requestedOsIndex;
            setLatencySamples (busProcessor_.getLatencySamples (cachedOsFactorIndex_));
        }
    }

    SF2Loader* loader = activeLoader_.load (std::memory_order_acquire);
    if (!voicePool_)
        return;

    // A full queue may have lost a note-off. Drain only one queue capacity per
    // block so an active producer cannot extend audio-thread work indefinitely,
    // then force all voices into release as a bounded state resynchronisation.
    const bool queueOverflowed = noteQueueOverflowed_.exchange (false, std::memory_order_acq_rel);
    UiNoteEvent uiNote {};
    for (std::size_t drained = 0;
         drained < maxQueuedNotes && noteQueue_.tryPop (uiNote);
         ++drained)
    {
        if (uiNote.noteOn)
        {
            const int bank = currentBank_.load (std::memory_order_relaxed);
            const int program = currentProgram_.load (std::memory_order_relaxed);
            if (loader != nullptr)
            {
                if (Sample* sample = loader->getSample (bank, program, uiNote.note, uiNote.velocity))
                    voicePool_->start (sample, uiNote.note, static_cast<float>(uiNote.velocity) / 127.0f);
            }
        }
        else
        {
            voicePool_->stop (uiNote.note);
        }
    }

    if (queueOverflowed)
    {
        voicePool_->stopAll();
        uiNoteQueueOverflowDiagnostic_.store (true, std::memory_order_release);
    }

    if (loader == nullptr)
        return;

    float* outL = buffer.getWritePointer(0);
    const int numSamples = buffer.getNumSamples();

    for (const auto event : midiMessages)
    {
        const auto msg = event.getMessage();

        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const int velocity = msg.getVelocity();
            const int bank = currentBank_.load (std::memory_order_relaxed);
            const int program = currentProgram_.load (std::memory_order_relaxed);
            Sample* sample = loader->getSample(bank, program, note, velocity);

            if (sample != nullptr)
                voicePool_->start(sample, note, static_cast<float>(velocity) / 127.0f);
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();
            voicePool_->stop(note);
        }
       else if (msg.isProgramChange())
       {
           const auto program = msg.getProgramChangeNumber();
           currentProgram_.store (program, std::memory_order_relaxed);
           if (program >= 0 && program < 8)
               requestQuickSlot (program + 1);
       }
        else if (msg.isPitchWheel())
        {
            // getPitchWheelValue() is 0..16383, center 8192. Normalize to
            // [-1, 1] and scale by the fixed +-2 semitone range so the DSP
            // reads the same units regardless of whether the bend came from
            // host MIDI or the UI wheel drag (postPitchWheel()).
            const int raw = msg.getPitchWheelValue();
            const float normalized = (static_cast<float> (raw) - 8192.0f) / 8192.0f;
            pitchBendSemitones_.store (juce::jlimit (-1.0f, 1.0f, normalized) * kPitchBendRangeSemitones,
                                       std::memory_order_relaxed);
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            // CC123/CC120 are represented by JUCE as controller messages as
            // well, so handle them before the generic controller switch.
            voicePool_->stopAll();
        }
        else if (msg.isController())
        {
            const int ccNumber = msg.getControllerNumber();
            const int ccValue = msg.getControllerValue();

            switch (ccNumber)
            {
                case 1: // Mod wheel -> vibrato depth. Holds its position.
                    modWheelValue_.store (static_cast<float> (ccValue) / 127.0f, std::memory_order_relaxed);
                    break;
                case 7: // Channel volume.
                    masterVolumeCc7_ = static_cast<float> (ccValue) / 127.0f;
                    break;
                case 10: // Pan.
                    panCc10_ = static_cast<float> (ccValue) / 127.0f;
                    break;
                case 11: // Expression.
                    expressionCc11_ = static_cast<float> (ccValue) / 127.0f;
                    break;
                case 64: // Sustain pedal.
                {
                    const bool held = ccValue >= 64;
                    sustainHeld_.store (held, std::memory_order_relaxed);
                    voicePool_->setSustainHeld (held);
                    break;
                }
                case 65: // Legato switch.
                {
                    const bool enabled = ccValue >= 64;
                    legatoEnabled_.store (enabled, std::memory_order_relaxed);
                    voicePool_->setLegatoEnabled (enabled);
                    cachedLegatoParamValue_ = enabled ? 1 : 0;
                    break;
                }
                case 71: // Filter resonance/offset (mapped to voice filter offset).
                {
                    if (auto* param = apvts_.getParameter (ParamIDs::voiceFilterOffset))
                    {
                        const float normalizedCc = static_cast<float> (ccValue) / 127.0f;
                        param->setValueNotifyingHost (normalizedCc);
                    }
                    break;
                }
                case 74: // Brightness (mapped to bus filter cutoff).
                {
                    if (auto* param = apvts_.getParameter (ParamIDs::busFilterCutoff))
                    {
                        const float normalizedCc = static_cast<float> (ccValue) / 127.0f;
                        param->setValueNotifyingHost (normalizedCc);
                    }
                    break;
                }
                default:
                    // Unsupported CCs are ignored per spec, not merely unused.
                    break;
            }
        }
   }

    // Mirror the voiceLegato APVTS param into legatoEnabled_ at the block
    // boundary, the same pattern as cachedOsFactorIndex_ above. A live CC65
    // message (handled just above) already pushed the atomic/VoicePool state
    // immediately and updated cachedLegatoParamValue_ to match, so this only
    // fires when the *param* changed (UI toggle or automation), not on every
    // block.
    {
        const auto legatoParam = apvts_.getRawParameterValue (ParamIDs::voiceLegato);
        const int requestedLegato = legatoParam ? static_cast<int> (legatoParam->load()) : cachedLegatoParamValue_;
        if (requestedLegato != cachedLegatoParamValue_)
        {
            cachedLegatoParamValue_ = requestedLegato;
            const bool enabled = requestedLegato != 0;
            legatoEnabled_.store (enabled, std::memory_order_relaxed);
            voicePool_->setLegatoEnabled (enabled);
        }
    }

    const auto driveParam = apvts_.getRawParameterValue(ParamIDs::voiceDrive);
    const auto curveParam = apvts_.getRawParameterValue(ParamIDs::voiceCurve);
    const auto velToDriveParam = apvts_.getRawParameterValue(ParamIDs::voiceVelToDrive);
    const auto filterRoutingParam = apvts_.getRawParameterValue(ParamIDs::voiceFilterRouting);
    const auto filterOffsetParam = apvts_.getRawParameterValue(ParamIDs::voiceFilterOffset);
    const auto polyLimitParam = apvts_.getRawParameterValue(ParamIDs::polyLimit);
    const float driveDb = driveParam ? driveParam->load() : 0.0f;
    const int curveId = curveParam ? static_cast<int>(curveParam->load()) : 0;
    const float velToDriveDb = velToDriveParam ? velToDriveParam->load() : 0.0f;
    const int filterRouting = filterRoutingParam ? static_cast<int>(filterRoutingParam->load()) : 0;
    const float filterOffsetCents = filterOffsetParam ? filterOffsetParam->load() : 0.0f;

    const auto envAttackParam = apvts_.getRawParameterValue(ParamIDs::envAttack);
    const auto envDecayParam = apvts_.getRawParameterValue(ParamIDs::envDecay);
    const auto envSustainParam = apvts_.getRawParameterValue(ParamIDs::envSustain);
    const auto envReleaseParam = apvts_.getRawParameterValue(ParamIDs::envRelease);
    const float attackMs = envAttackParam ? envAttackParam->load() : 0.0f;
    const float decayMs = envDecayParam ? envDecayParam->load() : 0.0f;
    const float sustainLevel = envSustainParam ? envSustainParam->load() : 100.0f;
    const float releaseMs = envReleaseParam ? envReleaseParam->load() : 0.0f;

   if (polyLimitParam)
       voicePool_->setPolyphony (static_cast<int> (polyLimitParam->load()));

    const float pitchBendSemitones = pitchBendSemitones_.load (std::memory_order_relaxed);
    const float vibratoDepthCents = modWheelValue_.load (std::memory_order_relaxed) * kMaxVibratoDepthCents;

    voicePool_->render(outL, numSamples, static_cast<int>(sampleRate_), driveDb, velToDriveDb,
                        curveId, filterRouting, filterOffsetCents,
                        attackMs, decayMs, sustainLevel, releaseMs,
                        pitchBendSemitones, vibratoDepthCents);

    // CC7 (volume) x CC11 (expression) is the standard MIDI gain-staging
    // combination; apply it to the mono voice sum before duplicating to
    // stereo so both channels share the same level.
    const float ccGain = masterVolumeCc7_ * expressionCc11_;
    if (ccGain != 1.0f)
        juce::FloatVectorOperations::multiply (outL, ccGain, numSamples);

   if (buffer.getNumChannels() > 1)
   {
       float* outR = buffer.getWritePointer(1);
       juce::FloatVectorOperations::copy(outR, outL, numSamples);

        // CC10 equal-power pan, applied post-duplication so a centered pan
        // (0.5) is a pure no-op and does not disturb the mono-summed signal
        // path above.
        if (panCc10_ != 0.5f)
        {
            const float panPos = juce::jlimit (0.0f, 1.0f, panCc10_);
            const float thetaLeft  = (1.0f - panPos) * juce::MathConstants<float>::halfPi;
            const float thetaRight = panPos * juce::MathConstants<float>::halfPi;
            const float gainL = std::sin (thetaLeft);
            const float gainR = std::sin (thetaRight);
            juce::FloatVectorOperations::multiply (outL, gainL, numSamples);
            juce::FloatVectorOperations::multiply (outR, gainR, numSamples);
        }
   }

   const auto tapeDriveParam = apvts_.getRawParameterValue(ParamIDs::busTapeDrive);
    const auto foldParam = apvts_.getRawParameterValue(ParamIDs::busFold);
    const auto filterCutoffParam = apvts_.getRawParameterValue (ParamIDs::busFilterCutoff);
    const auto filterResonanceParam = apvts_.getRawParameterValue (ParamIDs::busFilterResonance);
    const float tapeDrivePercent = tapeDriveParam ? tapeDriveParam->load() : 0.0f;
    const float foldPercent = foldParam ? foldParam->load() : 0.0f;
    const float filterCutoffHz = filterCutoffParam ? filterCutoffParam->load() : 20000.0f;
    const float filterResonancePercent = filterResonanceParam ? filterResonanceParam->load() : 0.0f;

    busProcessor_.process (buffer, tapeDrivePercent, foldPercent, filterCutoffHz,
                           filterResonancePercent, cachedOsFactorIndex_);

    // Dynamics is intentionally post-bus and pre-FX. It can catch peaks from
    // the nonlinear master stage without causing the chorus/reverb tails to
    // pump. The custom detector is stereo-linked, so one side never pulls the
    // other side's image around.
    const auto compThresholdP = apvts_.getRawParameterValue (ParamIDs::compThreshold);
    const auto compRatioP     = apvts_.getRawParameterValue (ParamIDs::compRatio);
    const auto compAttackP    = apvts_.getRawParameterValue (ParamIDs::compAttack);
    const auto compReleaseP   = apvts_.getRawParameterValue (ParamIDs::compRelease);
    const auto compMakeupP    = apvts_.getRawParameterValue (ParamIDs::compMakeup);
    const auto compMixP       = apvts_.getRawParameterValue (ParamIDs::compMix);

    dynamicsProcessor_.process (buffer,
                                compThresholdP ? compThresholdP->load() : -18.0f,
                                compRatioP     ? compRatioP->load()     : 3.0f,
                                compAttackP    ? compAttackP->load()    : 15.0f,
                                compReleaseP   ? compReleaseP->load()   : 180.0f,
                                compMakeupP    ? compMakeupP->load()    : 0.0f,
                                compMixP       ? compMixP->load()       : 0.0f);

    const auto chorusRateP  = apvts_.getRawParameterValue (ParamIDs::fxChorusRate);
    const auto chorusDepthP = apvts_.getRawParameterValue (ParamIDs::fxChorusDepth);
    const auto chorusMixP   = apvts_.getRawParameterValue (ParamIDs::fxChorusMix);
    const auto reverbRoomP  = apvts_.getRawParameterValue (ParamIDs::fxReverbRoom);
    const auto reverbDampP  = apvts_.getRawParameterValue (ParamIDs::fxReverbDamp);
    const auto reverbMixP   = apvts_.getRawParameterValue (ParamIDs::fxReverbMix);
    const auto delayMixP    = apvts_.getRawParameterValue (ParamIDs::fxDelayMix);
    const auto delayFeedbackP = apvts_.getRawParameterValue (ParamIDs::fxDelayFeedback);
    float bpm = 120.0f;
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto hostBpm = position->getBpm())
                bpm = static_cast<float> (*hostBpm);
        }
    }

    fxProcessor_.process (buffer,
                          chorusRateP  ? chorusRateP->load()  : 1.0f,
                          chorusDepthP ? chorusDepthP->load() / 100.0f : 0.3f,
                          chorusMixP   ? chorusMixP->load()   / 100.0f : 0.25f,
                          reverbRoomP  ? reverbRoomP->load()  / 100.0f : 0.4f,
                          reverbDampP  ? reverbDampP->load()  / 100.0f : 0.5f,
                          reverbMixP   ? reverbMixP->load()   / 100.0f : 0.2f,
                          delayMixP ? delayMixP->load() / 100.0f : 0.0f,
                          delayFeedbackP ? delayFeedbackP->load() / 100.0f : 0.35f,
                          bpm);

    const auto outTrimParam = apvts_.getRawParameterValue(ParamIDs::outTrim);
    const auto outMixParam = apvts_.getRawParameterValue(ParamIDs::outMix);
    const float outTrimDb = outTrimParam ? outTrimParam->load() : -3.0f;
    const float outTrimGain = std::pow(10.0f, outTrimDb / 20.0f);
    const float outMixGain = outMixParam ? outMixParam->load() / 100.0f : 1.0f;

    buffer.applyGain(outTrimGain * outMixGain);

    lastPeak_.store (buffer.getMagnitude (0, numSamples), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* RomplerProcessor::createEditor()
{
    return new RomplerEditor (*this);
}

void RomplerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto xml = std::make_unique<juce::XmlElement> ("EONDS50State");

    // Save APVTS parameters.
    if (auto paramXml = apvts_.copyState().createXml())
        xml->addChildElement (paramXml.release());

    // Save bank slot state.
    auto* banksXml = xml->createNewChildElement ("Banks");
    banksXml->setAttribute ("activeSlot", activeBankSlot_.load (std::memory_order_relaxed));
    for (int i = 0; i < maxBanks; ++i)
    {
        auto* slotXml = banksXml->createNewChildElement ("Slot");
        slotXml->setAttribute ("index", i);
        slotXml->setAttribute ("file", bankNames_[static_cast<std::size_t> (i)]);
    }

    copyXmlToBinary (*xml, destData);
}

void RomplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (! xml)
        return;

    // Restore APVTS parameters.
    if (auto* paramXml = xml->getChildByName (apvts_.state.getType()))
        apvts_.replaceState (juce::ValueTree::fromXml (*paramXml));

    // Restore bank slots.
    if (auto* banksXml = xml->getChildByName ("Banks"))
    {
        const int activeSlot = banksXml->getIntAttribute ("activeSlot", 0);
        for (auto* slotXml : banksXml->getChildIterator())
        {
            if (slotXml->getTagName() != "Slot")
            continue;
            const int idx = slotXml->getIntAttribute ("index", -1);
            const auto fileName = slotXml->getStringAttribute ("file", {});
            if (idx >= 0 && idx < maxBanks && fileName.isNotEmpty())
            {
                juce::File file (fileName);
                // Older state blobs stored only a filename. Keep accepting
                // those documents by checking the current directory first,
                // then the packaged SoundFonts directory.
                if (! file.existsAsFile())
                    file = getBundledSoundFontsDirectory().getChildFile (fileName);
                if (file.existsAsFile())
                    loadSoundFont (file, idx);
            }
        }
        switchBank (juce::jlimit (0, maxBanks - 1, activeSlot));
    }
}

void RomplerProcessor::loadSoundFont(const juce::File& file)
{
    loadSoundFont (file, activeBankSlot_.load (std::memory_order_relaxed));
}

void RomplerProcessor::loadSoundFont(const juce::File& file, int bankSlot)
{
    if (bankSlot < 0 || bankSlot >= maxBanks)
        return;

    auto newLoader = std::make_unique<SF2Loader>(static_cast<int>(sampleRate_));
    if (!newLoader->loadFile(file))
        return;

    // Keep the absolute identity so a captured preset can be restored even
    // when the working directory or host process changes.
    bankNames_[static_cast<std::size_t> (bankSlot)] = file.getFullPathName();

    // If this is the active slot, update currentBank/currentProgram and publish.
    if (bankSlot == activeBankSlot_.load (std::memory_order_relaxed))
    {
        const auto [bank, program] = newLoader->firstPresetProgram();
        currentBank_.store (bank, std::memory_order_relaxed);
        currentProgram_.store (program, std::memory_order_relaxed);
        activeLoader_.store (newLoader.get(), std::memory_order_release);
    }

    // Retire the old loader for this slot.
    auto& slot = sf2Loaders_[static_cast<std::size_t> (bankSlot)];
    if (slot)
        retiredLoaders_.push_back (std::move (slot));
    slot = std::move (newLoader);
}

void RomplerProcessor::removeBank(int bankSlot)
{
    if (bankSlot < 0 || bankSlot >= maxBanks)
        return;

    auto& slot = sf2Loaders_[static_cast<std::size_t> (bankSlot)];
    if (slot)
    {
        // If removing the active slot, clear activeLoader_ first.
        if (bankSlot == activeBankSlot_.load (std::memory_order_relaxed))
        {
            activeLoader_.store (nullptr, std::memory_order_release);
            currentBank_.store (0, std::memory_order_relaxed);
            currentProgram_.store (0, std::memory_order_relaxed);
        }
        retiredLoaders_.push_back (std::move (slot));
    }
    bankNames_[static_cast<std::size_t> (bankSlot)] = {};
}

void RomplerProcessor::switchBank(int bankSlot)
{
    if (bankSlot < 0 || bankSlot >= maxBanks)
        return;

    activeBankSlot_.store (bankSlot, std::memory_order_relaxed);

    auto* loader = sf2Loaders_[static_cast<std::size_t> (bankSlot)].get();
    activeLoader_.store (loader, std::memory_order_release);

    if (loader)
    {
        const auto [bank, program] = loader->firstPresetProgram();
        currentBank_.store (bank, std::memory_order_relaxed);
        currentProgram_.store (program, std::memory_order_relaxed);
    }
    else
    {
        currentBank_.store (0, std::memory_order_relaxed);
        currentProgram_.store (0, std::memory_order_relaxed);
    }
}

bool RomplerProcessor::isBankLoaded(int bankSlot) const noexcept
{
    if (bankSlot < 0 || bankSlot >= maxBanks)
        return false;
    return sf2Loaders_[static_cast<std::size_t> (bankSlot)] != nullptr;
}

// ---------------------------------------------------------------------------
// Bundled SoundFont
// ---------------------------------------------------------------------------
//
// At build time the packaged VST3/AU bundle is given an .sf2 alongside its
// moduleinfo.json, inside Contents/Resources. On macOS the plugin binary lives
// at <bundle>/Contents/MacOS/<name>, so the Resources sibling is found by
// walking up. The bundled font is offered during prepareToPlay() so a host that
// loads the plugin is immediately playable without a manual Load step.
namespace
{
    /** The exact filename picked as the startup default; must stay in sync
        with the bundling logic in plugins/rompler/CMakeLists.txt. */
    constexpr const char* kDefaultBundledSoundFontName = "Sonic_Mania_-_Korg_M1_Legacy_Soundfont.sf2";

#if JUCE_MAC
    /** <bundle>/Contents/Resources, located by walking up from this module's
        own on-disk path via dladdr. Works regardless of which bundle the
        host considers "main". Returns an invalid File outside a bundle. */
    juce::File resourcesDirectory()
    {
        Dl_info info;
        if (dladdr (reinterpret_cast<void*> (&resourcesDirectory), &info) == 0
            || info.dli_fname == nullptr)
            return {};

        return juce::File (juce::String (info.dli_fname))
                   .getParentDirectory()   // Contents/MacOS
                   .getParentDirectory()   // Contents
                   .getChildFile ("Resources");
    }
#endif

    /** Contents/Resources/SoundFonts, the folder the bundled SF2s are copied
        into by CMakeLists.txt. Non-macOS packaging does not yet bundle SF2s. */
    juce::File soundFontsDirectory()
    {
#if JUCE_MAC
        return resourcesDirectory().getChildFile ("SoundFonts");
#else
        return {};
#endif
    }

    /** The startup-default SF2, matched by exact filename (not "first .sf2
        found") so the deterministic default survives alongside the other
        bundled fonts in the same folder. */
    juce::File pathForBundledSoundFont()
    {
        const juce::File file = soundFontsDirectory().getChildFile (kDefaultBundledSoundFontName);
        return file.existsAsFile() ? file : juce::File {};
    }
} // namespace

void RomplerProcessor::loadBundledSoundFont()
{
    if (bundledFontLoaded_)
        return;

    const juce::File file = pathForBundledSoundFont();
    if (file.existsAsFile())
    {
        loadSoundFont (file, 0);
        bundledFontLoaded_ = isBankLoaded (0);
    }
}

juce::File RomplerProcessor::getBundledSoundFontsDirectory() const noexcept
{
    return soundFontsDirectory();
}

int RomplerProcessor::getPresetCount() const noexcept
{
    const int slot = activeBankSlot_.load (std::memory_order_relaxed);
    auto* loader = sf2Loaders_[static_cast<std::size_t> (slot)].get();
    return loader ? loader->presetCount() : 0;
}

juce::String RomplerProcessor::getPresetName (int presetIndex) const noexcept
{
    const int slot = activeBankSlot_.load (std::memory_order_relaxed);
    auto* loader = sf2Loaders_[static_cast<std::size_t> (slot)].get();
    return loader ? loader->presetName (presetIndex) : juce::String {};
}

std::pair<int, int> RomplerProcessor::getPresetBankProgram (int presetIndex) const noexcept
{
    const int slot = activeBankSlot_.load (std::memory_order_relaxed);
    auto* loader = sf2Loaders_[static_cast<std::size_t> (slot)].get();
    return loader ? loader->presetBankProgram (presetIndex) : std::pair<int, int> { 0, 0 };
}

void RomplerProcessor::selectPreset (int bank, int program) noexcept
{
    currentBank_.store (bank, std::memory_order_relaxed);
    currentProgram_.store (program, std::memory_order_relaxed);

    for (const auto* id : ParamSets::rotary)
        if (auto* parameter = apvts_.getParameter (id))
            parameter->setValueNotifyingHost (parameter->getDefaultValue());
}

namespace
{
void captureParameter (const juce::AudioProcessorValueTreeState& state,
                       const char* id, bool isChoice, juce::String choiceText,
                       std::vector<PresetParameterValue>& destination)
{
    if (const auto* parameter = state.getParameter (id))
    {
        PresetParameterValue value;
        value.id = id;
        value.isChoice = isChoice;
        value.value = parameter->getValue();
        value.text = std::move (choiceText);
        destination.push_back (std::move (value));
    }
}

juce::String currentChoiceText (const juce::AudioProcessorValueTreeState& state,
                                const char* id, const juce::StringArray& choices)
{
    if (const auto* parameter = state.getParameter (id))
    {
        const auto normalised = juce::jlimit (0.0f, 1.0f, parameter->getValue());
        const auto index = juce::jlimit (0, choices.size() - 1,
                                         juce::roundToInt (normalised * static_cast<float> (choices.size() - 1)));
        return choices[index];
    }
    return {};
}

void applyChoice (juce::AudioProcessorValueTreeState& state,
                  const PresetParameterValue& stored,
                  const juce::StringArray& choices)
{
    if (auto* parameter = state.getParameter (stored.id))
    {
        const int index = choices.indexOf (stored.text);
        if (index >= 0 && choices.size() > 1)
            parameter->setValueNotifyingHost (static_cast<float> (index) / static_cast<float> (choices.size() - 1));
    }
}
} // namespace

PresetDocument RomplerProcessor::capturePreset() const
{
    PresetDocument document;
    document.name = "Untitled";
    document.source = PresetSource::user;
    document.createdAtMs = juce::Time::getCurrentTime().toMilliseconds();
    document.modifiedAtMs = document.createdAtMs;

    const int slot = activeBankSlot_.load (std::memory_order_relaxed);
    document.soundFontPath = bankNames_[static_cast<std::size_t> (slot)];
    document.soundFontName = juce::File (document.soundFontPath).getFileName();
    document.bank = currentBank_.load (std::memory_order_relaxed);
    document.program = currentProgram_.load (std::memory_order_relaxed);

    for (const auto* id : ParamSets::rotary)
        captureParameter (apvts_, id, false, {}, document.parameters);

    captureParameter (apvts_, ParamIDs::voiceCurve, true,
                      currentChoiceText (apvts_, ParamIDs::voiceCurve, Choices::curve), document.parameters);
    captureParameter (apvts_, ParamIDs::voiceFilterRouting, true,
                      currentChoiceText (apvts_, ParamIDs::voiceFilterRouting, Choices::filterRouting), document.parameters);
    captureParameter (apvts_, ParamIDs::voiceLegato, true,
                      currentChoiceText (apvts_, ParamIDs::voiceLegato, Choices::legato), document.parameters);
    return document;
}

RomplerProcessor::ApplyStatus RomplerProcessor::applyPreset (const PresetDocument& document, const juce::File& resolvedSoundFont)
{
    if (! resolvedSoundFont.existsAsFile())
        return ApplyStatus::soundFontMissing;

    // PresetDocument::bank is the SoundFont MIDI bank, not our internal
    // multi-bank slot. Replace the currently selected slot, then restore the
    // document's bank/program pair after the loader has published.
    const int bankSlot = juce::jlimit (0, maxBanks - 1,
                                       activeBankSlot_.load (std::memory_order_relaxed));
    loadSoundFont (resolvedSoundFont, bankSlot);
    if (! isBankLoaded (bankSlot))
        return ApplyStatus::soundFontLoadFailed;

    switchBank (bankSlot);
    selectPreset (document.bank, document.program);

    for (const auto& stored : document.parameters)
    {
        if (stored.isChoice)
        {
            if (stored.id == ParamIDs::voiceCurve)
                applyChoice (apvts_, stored, Choices::curve);
            else if (stored.id == ParamIDs::voiceFilterRouting)
                applyChoice (apvts_, stored, Choices::filterRouting);
            else if (stored.id == ParamIDs::voiceLegato)
                applyChoice (apvts_, stored, Choices::legato);
        }
        else if (auto* parameter = apvts_.getParameter (stored.id))
        {
            parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, stored.value));
        }
    }
    return ApplyStatus::ok;
}

RomplerProcessor::ApplyStatus RomplerProcessor::applyPreset (const PresetDocument& document)
{
    return applyPreset (document, juce::File (document.soundFontPath));
}

void RomplerProcessor::requestQuickSlot (int slot) noexcept
{
    if (slot < 1 || slot > 8)
        return;
    pendingQuickSlot_.store (slot, std::memory_order_release);
    triggerAsyncUpdate();
}

void RomplerProcessor::handleAsyncUpdate()
{
    const auto slot = pendingQuickSlot_.exchange (0, std::memory_order_acquire);
    if (slot != 0 && onQuickSlotRequested)
        onQuickSlotRequested (slot);
}

void RomplerProcessor::postNote (int note, bool on, int velocity)
{
    // When the queue is full the new event is dropped and processBlock() forces
    // an all-notes-off recovery at the next block boundary. This prevents a
    // lost note-off from leaving a voice stuck indefinitely.
    const UiNoteEvent event { juce::jlimit (0, 127, note),
                              juce::jlimit (0, 127, velocity),
                              on };
    if (! noteQueue_.tryPush (event))
        noteQueueOverflowed_.store (true, std::memory_order_relaxed);
}

bool RomplerProcessor::consumeUiNoteQueueOverflow() noexcept
{
    return uiNoteQueueOverflowDiagnostic_.exchange (false, std::memory_order_acq_rel);
}

void RomplerProcessor::postPitchWheel (float normalizedValue) noexcept
{
    // Message-thread UI drag; writes the same atomic that host MIDI pitch
    // wheel messages write in processBlock(), so both sources share one
    // source of truth and never fight each other (last write wins, which is
    // the same behavior a real hardware controller would have if two
    // control surfaces both touched the same wheel).
    pitchBendSemitones_.store (juce::jlimit (-1.0f, 1.0f, normalizedValue) * kPitchBendRangeSemitones,
                               std::memory_order_relaxed);
}

void RomplerProcessor::postModWheel (float normalizedValue) noexcept
{
    modWheelValue_.store (juce::jlimit (0.0f, 1.0f, normalizedValue), std::memory_order_relaxed);
}

} // namespace aod

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new aod::RomplerProcessor();
}
