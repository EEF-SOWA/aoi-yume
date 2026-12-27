#include "PresetBrowserOverlay.h"

#include <algorithm>

namespace aod
{

namespace
{
const juce::Colour overlayBackground { 0xf2080d13 };
const juce::Colour overlayPanel { 0xff16202b };
const juce::Colour overlayText { 0xfff0ebdc };
const juce::Colour overlayMuted { 0xffa7bac9 };
const juce::Colour overlayAccent { 0xff6cc2dc };
}

PresetBrowserOverlay::PresetBrowserOverlay (PresetLibrary& library)
    : library_ (library)
{
    setOpaque (true);
    setInterceptsMouseClicks (true, true);

    title_.setText ("PRESET LIBRARY", juce::dontSendNotification);
    title_.setFont (juce::Font (juce::FontOptions ("Avenir Next", 16.0f, juce::Font::bold)));
    title_.setColour (juce::Label::textColourId, overlayText);
    addAndMakeVisible (title_);

    searchEditor_.setTextToShowWhenEmpty ("SEARCH PRESETS", overlayMuted);
    searchEditor_.setFont (juce::Font (juce::FontOptions ("Avenir Next", 12.5f, juce::Font::plain)));
    searchEditor_.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff081018));
    searchEditor_.setColour (juce::TextEditor::textColourId, overlayText);
    searchEditor_.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff2c3d4f));
    searchEditor_.setColour (juce::TextEditor::focusedOutlineColourId, overlayAccent);
    searchEditor_.onTextChange = [this] { applyQuery(); };
    addAndMakeVisible (searchEditor_);

    categoryBox_.addItem ("ALL CATEGORIES", 1);
    categoryBox_.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff081018));
    categoryBox_.setColour (juce::ComboBox::textColourId, overlayText);
    categoryBox_.setColour (juce::ComboBox::arrowColourId, overlayAccent);
    categoryBox_.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff2c3d4f));
    categoryBox_.onChange = [this] { applyQuery(); };
    addAndMakeVisible (categoryBox_);

    list_.setRowHeight (40);
    list_.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff081018));
    list_.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff2c3d4f));
    addAndMakeVisible (list_);

    upButton_.onClick = [this]
    {
        list_.selectRow (juce::jmax (0, list_.getSelectedRow() - 1), true);
    };
    downButton_.onClick = [this]
    {
        list_.selectRow (juce::jmin (getNumRows() - 1, list_.getSelectedRow() < 0 ? 0 : list_.getSelectedRow() + 1), true);
    };
    enterButton_.onClick = [this] { invokeSelected(); };
    escapeButton_.onClick = [this]
    {
        if (onCloseRequested)
            onCloseRequested();
    };
    saveButton_.onClick = [this] { chooseDirty (DirtyChoice::save); };
    discardButton_.onClick = [this] { chooseDirty (DirtyChoice::discard); };
    cancelButton_.onClick = [this] { chooseDirty (DirtyChoice::cancel); };
    for (auto* button : { &upButton_, &downButton_, &enterButton_, &escapeButton_,
                          &saveButton_, &discardButton_, &cancelButton_ })
        addAndMakeVisible (*button);

    dirtyPrompt_.setText ("UNSAVED CHANGES", juce::dontSendNotification);
    dirtyPrompt_.setColour (juce::Label::textColourId, overlayText);
    dirtyPrompt_.setMinimumHorizontalScale (0.78f);
    addAndMakeVisible (dirtyPrompt_);
    setDirty (false);
    refresh();
}

PresetBrowserOverlay::~PresetBrowserOverlay() = default;

void PresetBrowserOverlay::refresh()
{
    categoryBox_.clear (juce::dontSendNotification);
    categoryBox_.addItem ("ALL CATEGORIES", 1);
    int itemId = 2;
    for (const auto& category : library_.categories())
        categoryBox_.addItem (category, itemId++);
    categoryBox_.setSelectedId (1, juce::dontSendNotification);
    applyQuery();
}

void PresetBrowserOverlay::setCurrentUuid (const juce::String& uuid)
{
    currentUuid_ = uuid;
    const auto it = std::find_if (rows_.begin(), rows_.end(),
                                  [&uuid] (const auto* row) { return row->document.uuid == uuid; });
    if (it != rows_.end())
        list_.selectRow (static_cast<int> (std::distance (rows_.begin(), it)), false);
}

void PresetBrowserOverlay::setDirty (bool isDirty)
{
    dirty_ = isDirty;
    dirtyPrompt_.setVisible (dirty_);
    saveButton_.setVisible (dirty_);
    discardButton_.setVisible (dirty_);
    cancelButton_.setVisible (dirty_);
    resized();
}

void PresetBrowserOverlay::applyQuery()
{
    PresetQuery query;
    query.text = searchEditor_.getText();
    const int selected = categoryBox_.getSelectedId();
    if (selected > 1)
        query.category = categoryBox_.getText();
    rows_ = library_.search (query);
    list_.updateContent();
    setCurrentUuid (currentUuid_);
    if (list_.getSelectedRow() < 0 && !rows_.empty())
        list_.selectRow (0, false);
    repaint();
}

int PresetBrowserOverlay::getNumRows()
{
    return static_cast<int> (rows_.size());
}

void PresetBrowserOverlay::paintListBoxItem (int rowNumber, juce::Graphics& g, int width,
                                             int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= getNumRows())
        return;
    const auto& row = *rows_[static_cast<std::size_t> (rowNumber)];
    g.fillAll (rowIsSelected ? overlayAccent.withAlpha (0.22f)
                             : ((rowNumber % 2 != 0) ? juce::Colour (0xff0c151f) : juce::Colour (0xff081018)));
    if (rowIsSelected)
    {
        g.setColour (overlayAccent);
        g.fillRect (0, 2, 3, height - 4);
    }
    g.setColour (overlayText);
    g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 12.5f, juce::Font::bold)));
    g.drawText (row.document.name.isEmpty() ? "UNTITLED" : row.document.name,
                12, 4, width - 120, 18, juce::Justification::centredLeft, true);
    g.setColour (overlayMuted);
    g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 10.5f, juce::Font::plain)));
    const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");
    const auto detail = row.document.category + sep +
                        juce::String (row.document.bank) + ":" + juce::String (row.document.program) +
                        (row.document.source == PresetSource::factory ? "  FACTORY" : "  USER") +
                        (row.soundFontMissing ? (sep + "RELINK") : "");
    g.drawText (detail, 12, 22, width - 24, 15, juce::Justification::centredLeft, true);
}

void PresetBrowserOverlay::selectedRowsChanged (int lastRowChanged)
{
    if (lastRowChanged >= 0 && lastRowChanged < getNumRows())
        currentUuid_ = rows_[static_cast<std::size_t> (lastRowChanged)]->document.uuid;
}

void PresetBrowserOverlay::invokeSelected()
{
    const int row = list_.getSelectedRow();
    if (row < 0 || row >= getNumRows())
        return;
    const auto uuid = rows_[static_cast<std::size_t> (row)]->document.uuid;
    if (dirty_)
    {
        dirtyPrompt_.setVisible (true);
        currentUuid_ = uuid;
        return;
    }
    if (onLoadRequested)
        onLoadRequested (uuid);
}

void PresetBrowserOverlay::chooseDirty (DirtyChoice choice)
{
    const auto uuid = currentUuid_;
    if (onDirtyChoice)
        onDirtyChoice (uuid, choice);
}

bool PresetBrowserOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onCloseRequested)
            onCloseRequested();
        return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
        invokeSelected();
        return true;
    }
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        const int delta = key == juce::KeyPress::upKey ? -1 : 1;
        const auto selected = list_.getSelectedRow() < 0 ? 0 : list_.getSelectedRow() + delta;
        list_.selectRow (juce::jlimit (0, juce::jmax (0, getNumRows() - 1), selected), true);
        return true;
    }
    return false;
}

void PresetBrowserOverlay::paint (juce::Graphics& g)
{
    g.fillAll (overlayBackground);
    const auto panel = getLocalBounds().toFloat().reduced (24.0f);
    g.setColour (juce::Colour (0x8a000000));
    g.fillRoundedRectangle (panel.translated (0.0f, 4.0f), 12.0f);
    g.setColour (overlayPanel);
    g.fillRoundedRectangle (panel, 12.0f);
    g.setColour (overlayAccent.withAlpha (0.45f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 12.0f, 1.0f);
}

void PresetBrowserOverlay::resized()
{
    auto area = getLocalBounds().reduced (40);
    title_.setBounds (area.removeFromTop (32));
    area.removeFromTop (4);
    auto filters = area.removeFromTop (32);
    searchEditor_.setBounds (filters.removeFromLeft (256));
    filters.removeFromLeft (8);
    categoryBox_.setBounds (filters.removeFromLeft (192));
    area.removeFromTop (12);
    auto footer = area.removeFromBottom (36);
    area.removeFromBottom (8);
    list_.setBounds (area);

    constexpr int fullDirtyWidth = 736;
    const float scale = (dirty_ && footer.getWidth() > 0 && footer.getWidth() < fullDirtyWidth)
        ? static_cast<float> (footer.getWidth()) / static_cast<float> (fullDirtyWidth)
        : 1.0f;
    const auto W = [scale] (int px) { return juce::jmax (1, juce::roundToInt (static_cast<float> (px) * scale)); };
    const auto G = [scale] (int px) { return juce::jmax (4, juce::roundToInt (static_cast<float> (px) * scale)); };

    upButton_.setBounds (footer.removeFromLeft (W (64)));
    footer.removeFromLeft (G (8));
    downButton_.setBounds (footer.removeFromLeft (W (72)));
    footer.removeFromLeft (G (8));
    enterButton_.setBounds (footer.removeFromLeft (W (84)));
    footer.removeFromLeft (G (8));
    escapeButton_.setBounds (footer.removeFromLeft (W (84)));
    if (dirty_)
    {
        footer.removeFromLeft (G (12));
        dirtyPrompt_.setBounds (footer.removeFromLeft (W (136)));
        footer.removeFromLeft (G (8));
        saveButton_.setBounds (footer.removeFromLeft (W (72)));
        footer.removeFromLeft (G (8));
        discardButton_.setBounds (footer.removeFromLeft (W (88)));
        footer.removeFromLeft (G (8));
        cancelButton_.setBounds (scale < 1.0f ? footer : footer.removeFromLeft (76));
    }
}

} // namespace aod
