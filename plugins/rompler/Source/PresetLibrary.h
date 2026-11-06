#pragma once
#include "PresetModel.h"
#include "PresetStorage.h"
#include "SoundFontResolver.h"
#include <functional>
#include <vector>
namespace aod
{
struct PresetEntryModel { PresetDocument document; juce::File file; bool soundFontMissing = false; bool invalid = false; bool upgradeRequired = false; };
struct PresetQuery { juce::String text, category; };
enum class LibraryStatus { ok, writeFailed };
class PresetLibrary
{
public:
    PresetLibrary (juce::File userRoot, juce::File factoryRoot);
    void rescan();
    [[nodiscard]] const std::vector<PresetEntryModel>& entries() const noexcept;
    [[nodiscard]] std::vector<const PresetEntryModel*> search (const PresetQuery&) const;
    [[nodiscard]] const PresetEntryModel* findByUuid (const juce::String&) const;
    [[nodiscard]] juce::StringArray categories() const;
    [[nodiscard]] LibraryStatus saveAs (PresetDocument, const juce::String&, juce::String&);
    [[nodiscard]] juce::String proposeUniqueName (const juce::String&) const;
    void setSoundFontResolver (SoundFontResolver resolver);
    [[nodiscard]] SoundFontResolver::Result resolveSoundFont (const PresetDocument&) const;
    std::function<void()> onCatalogueChanged;
private:
    juce::File userRoot_, factoryRoot_; std::vector<PresetEntryModel> entries_; SoundFontResolver resolver_;
};
}
