#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <array>
#include <vector>
#include <functional>

#include "PluginProcessor.h"
#include "Parameters.h"
#include "PresetBrowserOverlay.h"

#if defined(MELATONIN_INSPECTOR_ENABLED)
#include <melatonin_inspector/melatonin_inspector.h>
#endif

namespace aod
{

// Restrained nocturnal palette ("Aoi YUME / Blue Dream"):
// aizome indigo-sumi chassis, tiered slate-indigo module plates, warm rice-paper
// ivory legends, moonlit celadon indicators, and cinnabar/amber seal & drive accents.
// Single top-left 45-degree light source across chassis, panels, wells, and knobs.
namespace theme
{
    // Spacing tokens (4 px grid)
    namespace space
    {
        inline constexpr int s4  = 4;
        inline constexpr int s8  = 8;
        inline constexpr int s12 = 12;
        inline constexpr int s16 = 16;
        inline constexpr int s24 = 24;
    }

    // Corner radius tokens
    namespace radius
    {
        inline constexpr float sm = 4.0f;
        inline constexpr float md = 8.0f;
        inline constexpr float lg = 12.0f;
    }

    // Typographic scale (5 steps, >= 10.5 px at 100% design scale)
    namespace type
    {
        inline constexpr float caption = 10.5f;
        inline constexpr float label   = 11.5f;
        inline constexpr float body    = 12.5f;
        inline constexpr float subhead = 14.0f;
        inline constexpr float title   = 22.0f;
    }

    // Primary chassis and tiered panel surfaces
    inline juce::Colour body         { 0xff10171f };
    inline juce::Colour body2        { 0xff0a0f15 };
    inline juce::Colour bodyEdge     { 0xff283848 };

    // Control panels - tiered indigo-slate (primary > secondary > utility)
    inline juce::Colour panelPrimary { 0xff1a2532 };
    inline juce::Colour panel        { 0xff16202b };
    inline juce::Colour panelUtility { 0xff121b25 };
    inline juce::Colour panelEdge    { 0xff2c3d4f };
    inline juce::Colour panelEdgeHi  { 0xff3b5268 };
    inline juce::Colour panelRule    { 0xff243343 };

    // Text - warm rice-paper ivory & high-contrast misty slate (>= 4.5:1 on panels)
    inline juce::Colour ink          { 0xfff0ebdc };
    inline juce::Colour inkSoft      { 0xffa7bac9 };
    inline juce::Colour inkMuted     { 0xff8196a8 };

    // Moonlit celadon accents
    inline juce::Colour mint         { 0xff6cc2dc };
    inline juce::Colour mintDeep     { 0xff356f88 };
    inline juce::Colour mintSubtle   { 0xff295368 };
    inline juce::Colour mintGlow     { 0xffbbe5f2 };

    // Hot / drive controls - warm amber-lacquer emphasis (saturation only)
    inline juce::Colour hot          { 0xffdf914d };
    inline juce::Colour hotDeep      { 0xff9a5828 };
    inline juce::Colour hotSubtle    { 0xff6d4122 };
    inline juce::Colour sealRed      { 0xffae4435 };

    // Knob materials (45-deg top-left matte phenolic light grammar)
    inline juce::Colour knobCream    { 0xffece6d6 };
    inline juce::Colour knobShadow   { 0xff96a1ab };
    inline juce::Colour knobWell     { 0xff060a0f };
    inline juce::Colour knobSide     { 0xff101720 };
    inline juce::Colour knobCap      { 0xff1d2834 };
    inline juce::Colour knobCapHi    { 0xff465768 };
    inline juce::Colour knobRim      { 0xff7e8f9e };
    inline juce::Colour knobPointer  { 0xfff6f2e6 };

    // LED palette
    inline juce::Colour ledRed       { 0xffd15145 };
    inline juce::Colour ledHot       { 0xffdf914d };
    inline juce::Colour ledMint      { 0xff6cc2dc };
    inline juce::Colour ledOff       { 0xff131e29 };

    // Display area - midnight obsidian
    inline juce::Colour displayBg    { 0xff081018 };
    inline juce::Colour displayFg    { 0xff132333 };
    inline juce::Colour displayOn    { 0xff96d9ec };
    inline juce::Colour keyFelt      { 0xff702c27 };
}

inline juce::Font makeFont (float pt, bool bold)
{
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
    return juce::Font (juce::FontOptions ("Avenir Next", pt, style)
                           .withKerningFactor (bold ? 0.012f : 0.018f));
}

inline juce::Font makeDisplayFont (float pt, bool bold = true)
{
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
    return juce::Font (juce::FontOptions ("DIN Alternate", pt, style)
                           .withKerningFactor (0.02f));
}

class DepthLabel : public juce::Label
{
public:
    using juce::Label::Label;

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().reduced (1);
        const auto bg = findColour (juce::Label::backgroundColourId);
        if (! bg.isTransparent())
        {
            g.setColour (bg);
            g.fillRoundedRectangle (area.toFloat(), 4.0f);
        }
        const auto text = getText();
        if (text.isEmpty())
            return;

        g.setFont (getFont());
        const auto justification = getJustificationType();
        const auto colour = findColour (juce::Label::textColourId);
        g.setColour (juce::Colour (0x52000000));
        g.drawFittedText (text, area.translated (0, 1), justification, 2,
                          getMinimumHorizontalScale());
        g.setColour (colour);
        g.drawFittedText (text, area, justification, 2,
                          getMinimumHorizontalScale());
    }
};

class HardwareButton final : public juce::TextButton
{
public:
    explicit HardwareButton (const juce::String& text) : juce::TextButton (text) {}

    void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HardwareButton)
};

class SectionBox final : public juce::Component
{
public:
    enum class Tier { primary, secondary, utility };

    explicit SectionBox (const juce::String& title,
                         const juce::String& subtitle = {},
                         Tier tier = Tier::secondary);
    ~SectionBox() override;
    void setUiScale (float scale);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    DepthLabel title_;
    DepthLabel subtitle_;
    Tier tier_ = Tier::secondary;
    float uiScale_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionBox)
};

class Knob final : public juce::Component,
                   public juce::SettableTooltipClient,
                   private juce::AudioProcessorParameter::Listener,
                   private juce::AsyncUpdater,
                   private juce::Timer
{
public:
    enum class Tier { hero, standard, utility };

    explicit Knob (juce::RangedAudioParameter& param,
                   bool hot = false,
                   Tier tier = Tier::standard);
    ~Knob() override;

    void setNameOverride (const juce::String& label)
    {
        name_.setText (label, juce::dontSendNotification);
        if (label.isNotEmpty())
            slider_.setTitle (label);
    }

    void setAccessibleName (const juce::String& name)
    {
        if (name.isNotEmpty())
            slider_.setTitle (name);
    }

    void syncFromParameter();
    [[nodiscard]] bool isAtInitState() const noexcept { return atInit_; }

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    [[nodiscard]] juce::String readoutText();

    bool keyPressed (const juce::KeyPress&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (juce::Component::FocusChangeType) override;
    void focusLost (juce::Component::FocusChangeType) override;

    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}

private:
    void nudge (int direction, bool fine) noexcept;
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void setReadoutVisible (bool shouldBeVisible);
    void refreshInitState();

    [[maybe_unused]] juce::RangedAudioParameter& param_;
    juce::Slider slider_;
    DepthLabel name_;
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
    float lastDragY_ = 0.0f;
    Tier tier_ = Tier::standard;
    bool hot_ = false;
    bool hovered_ = false;
    bool readoutVisible_ = false;
    bool pressed_ = false;
    bool atInit_ = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};

class Switch final : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    explicit Switch (juce::AudioParameterChoice& param, const juce::String& label = {}, bool leds = false);
    ~Switch() override;

    void setLabel (const juce::String& s)
    {
        label_.setText (s, juce::dontSendNotification);
        if (s.isNotEmpty())
            box_.setTitle (s);
    }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool keyPressed (const juce::KeyPress&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (juce::Component::FocusChangeType) override;
    void focusLost (juce::Component::FocusChangeType) override;

private:
    void advanceChoice (int direction = 1);

    [[maybe_unused]] juce::AudioParameterChoice& param_;
    DepthLabel label_;
    juce::ComboBox box_;
    std::unique_ptr<juce::ComboBoxParameterAttachment> attachment_;
    juce::Rectangle<int> pill_;
    float lastDragY_ = 0.0f;
    bool steppedByDrag_ = false;
    bool hovered_ = false;
    bool leds_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Switch)
};

class Toggle final : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    explicit Toggle (juce::AudioParameterChoice& param,
                     const juce::String& label = {},
                     bool labelAtBottom = false);
    ~Toggle() override;

    void setLabel (const juce::String& s)
    {
        label_.setText (s, juce::dontSendNotification);
        if (s.isNotEmpty())
            box_.setTitle (s);
    }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

    bool keyPressed (const juce::KeyPress&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (juce::Component::FocusChangeType) override;
    void focusLost (juce::Component::FocusChangeType) override;

private:
    [[maybe_unused]] juce::AudioParameterChoice& param_;
    DepthLabel label_;
    juce::ComboBox box_;
    std::unique_ptr<juce::ComboBoxParameterAttachment> attachment_;
    juce::Rectangle<int> pill_;
    bool labelAtBottom_ = false;
    bool hovered_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Toggle)
};

class PitchWheel final : public juce::Component
{
public:
    explicit PitchWheel (std::function<void (float)> onChange);
    ~PitchWheel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setValue (float normalizedValue);

private:
    std::function<void (float)> onChange_;
    DepthLabel label_;
    float value_ = 0.0f;
    bool dragging_ = false;
    bool hovered_ = false;
    float dragStartY_ = 0.0f;
    float dragStartValue_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchWheel)
};

class ModWheel final : public juce::Component
{
public:
    explicit ModWheel (std::function<void (float)> onChange);
    ~ModWheel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setValue (float normalizedValue);

private:
    std::function<void (float)> onChange_;
    DepthLabel label_;
    float value_ = 0.0f;
    bool dragging_ = false;
    bool hovered_ = false;
    float dragStartY_ = 0.0f;
    float dragStartValue_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModWheel)
};

class Stepper final : public juce::Component,
                      public juce::SettableTooltipClient,
                      private juce::AudioProcessorParameter::Listener,
                      private juce::AsyncUpdater
{
public:
    explicit Stepper (juce::RangedAudioParameter& param, const juce::String& label = {});
    ~Stepper() override;

    void setLabel (const juce::String& s)
    {
        label_.setText (s, juce::dontSendNotification);
        if (s.isNotEmpty())
            slider_.setTitle (s);
    }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool keyPressed (const juce::KeyPress&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (juce::Component::FocusChangeType) override;
    void focusLost (juce::Component::FocusChangeType) override;

    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}

private:
    void handleAsyncUpdate() override;

    [[maybe_unused]] juce::RangedAudioParameter& param_;
    DepthLabel label_;
    juce::Slider slider_;
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
    juce::Rectangle<int> readoutRect_;
    float lastDragY_ = 0.0f;
    bool dragged_ = false;
    bool hovered_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Stepper)
};

class PeakMeter final : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    PeakMeter();
    ~PeakMeter() override;

    void setLevel (float level);   // 0..1
    [[nodiscard]] bool isClipped() const noexcept { return clipped_; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    static constexpr int numSegments = 16;
    static constexpr float clipThreshold = 0.98f;
    static constexpr float peakHoldFall = 0.025f;
    float level_ = 0.0f;
    float peakHold_ = 0.0f;
    bool clipped_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PeakMeter)
};

class GainReductionMeter final : public juce::Component,
                                 public juce::SettableTooltipClient
{
public:
    GainReductionMeter();
    ~GainReductionMeter() override;

    void setReductionDb (float reductionDb);
    [[nodiscard]] float peakHoldDb() const noexcept { return peakHoldDb_; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    static constexpr int numSegments = 6;
    [[nodiscard]] int holdSegmentFor (int lit) const noexcept;
    static constexpr float holdFallDb = 0.9f;
    float reductionDb_ = 0.0f;
    float peakHoldDb_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GainReductionMeter)
};

struct PianoKey
{
    int note = 0;
    bool black = false;
    int whiteIndex = 0;
};

class Keyboard final : public juce::Component
{
public:
    Keyboard();
    ~Keyboard() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setKeyRange (int lowNote, int numKeys);
    void setNoteOn (int note, bool on);
    [[nodiscard]] bool isNoteLit (int note) const;
    void setNoteCallback (std::function<void (int, bool)> cb) { noteCallback_ = std::move (cb); }
    int findNote (juce::Point<float>) const;

private:
    juce::Rectangle<int> boundsFor (const PianoKey&) const;

    std::vector<PianoKey> keys_;
    int numWhite_ = 0;
    int pressedNote_ = -1;
    juce::HashMap<int, bool> lit_;
    std::function<void (int, bool)> noteCallback_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Keyboard)
};

struct PresetEntry
{
    int bank = 0;
    int program = 0;
    juce::String name;
};

class BankBrowser final : public juce::Component,
                          private juce::ListBoxModel
{
public:
    BankBrowser();
    ~BankBrowser() override;

    void setPresets (std::vector<PresetEntry> presets);
    void setCurrent (int bank, int program);
    void setOnSelect (std::function<void (int, int)> cb) { onSelect_ = std::move (cb); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics&, int width,
                           int height, bool rowIsSelected) override;
    void selectedRowsChanged (int lastRowChanged) override;

    void buildBanks();
    void filterFor (int bank);

    DepthLabel headerLabel_;
    juce::ComboBox bankCombo_;
    juce::ListBox list_ { "preset list", this };
    DepthLabel emptyHint_;
    std::vector<PresetEntry> presets_;
    std::vector<int> banks_;
    std::vector<int> filtered_;
    int selectedBank_ = -1;
    std::function<void (int, int)> onSelect_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BankBrowser)
};

class EnvelopeGraph final : public juce::Component,
                            private juce::AudioProcessorParameter::Listener,
                            private juce::AsyncUpdater
{
public:
    EnvelopeGraph (juce::RangedAudioParameter& attack,
                   juce::RangedAudioParameter& decay,
                   juce::RangedAudioParameter& sustain,
                   juce::RangedAudioParameter& release);
    ~EnvelopeGraph() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { repaint(); }
    juce::Point<float> pointFor (int stage, juce::Rectangle<float> area) const;

    std::array<juce::RangedAudioParameter*, 4> params_;
    std::array<juce::Slider, 4> sliders_;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 4> attachments_;
    int activeStage_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EnvelopeGraph)
};

class RomplerEditor final : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit RomplerEditor (RomplerProcessor& processorRef);
    ~RomplerEditor() override;

    void setPresetHeaderDocument (const PresetDocument& document);
    void markPresetHeaderSaved();
    [[nodiscard]] bool isPresetHeaderDirty() const noexcept { return presetDirty_; }

    void openPresetBrowser();
    void closePresetBrowser();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    [[nodiscard]] juce::Rectangle<int> getSkinCanvasBoundsForTesting() const noexcept;
    void syncFromProcessor() { timerCallback(); }

private:
    RomplerProcessor& processor_;
    PresetLibrary presetLibrary_;

    DepthLabel brandTitle_;
    DepthLabel brandSub2_;
    DepthLabel presetName_;
    DepthLabel presetDirtyIndicator_;

    SectionBox voiceBox_;
    SectionBox busBox_;
    SectionBox compBox_;
    SectionBox envBox_;
    SectionBox fxBox_;
    std::unique_ptr<EnvelopeGraph> envGraph_;

    // Order: VOICE (0-5), BUS (6-10, 29-30), FX (11-16, 27-28),
    // ENV (17-20), COMP (21-26), VOICE legato toggle (31).
    std::array<std::unique_ptr<juce::Component>, 32> controls_;

    std::unique_ptr<PitchWheel> pitchWheel_;
    std::unique_ptr<ModWheel> modWheel_;

    DepthLabel compPathLabel_;
    GainReductionMeter gainReductionMeter_;

    DepthLabel sfLabel_;
    DepthLabel sfDisplay_;
    DepthLabel bankDigits_;
    DepthLabel outputLabel_;
    HardwareButton loadButton_ { "LOAD" };
    PeakMeter peakMeter_;

    std::unique_ptr<BankBrowser> bankBrowser_;
    std::unique_ptr<PresetBrowserOverlay> presetOverlay_;
    HardwareButton presetButton_ { "PRESETS" };
    Keyboard keyboard_;

    juce::Rectangle<int> nocturneRect_;
    juce::Rectangle<int> dockRect_;
    juce::Rectangle<int> wheelWellRect_;

    std::unique_ptr<juce::LookAndFeel> lnf_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    PresetDocument activePreset_;
    bool hasActivePreset_ = false;
    bool presetDirty_ = false;
    juce::String lastLoadedFile_;

    std::uint64_t uiNotesLo_ = 0;
    std::uint64_t uiNotesHi_ = 0;
    int uiOsFactorIdx_ = -1;
    int uiPolyLimit_ = -1;

    std::unique_ptr<juce::TooltipWindow> tooltipWindow_;

    void refreshDisplay();
    void refreshPresetHeader();
    void refreshPresetList();
    void updateBankDigits();
    void loadPresetUuid (const juce::String& uuid);
    void handlePresetDirtyChoice (const juce::String& uuid, PresetBrowserOverlay::DirtyChoice choice);
    void onLoadButtonClicked();
    void layoutVoiceControls (juce::Rectangle<int> area);
    void layoutBusControls (juce::Rectangle<int> area);
    void layoutCompControls (juce::Rectangle<int> area);
    void layoutEnvControls (juce::Rectangle<int> area);
    void layoutFxControls (juce::Rectangle<int> area);
    [[nodiscard]] juce::Rectangle<float> skinCanvasBounds() const noexcept;

    void timerCallback() override;

#if defined(MELATONIN_INSPECTOR_ENABLED)
    melatonin::Inspector inspector { *this, false };
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RomplerEditor)
};

} // namespace aod
