#include "PresetLibrary.h"

namespace aod
{
namespace { juce::int64 now() { return juce::Time::currentTimeMillis(); } juce::String fold (juce::String s) { return s.toLowerCase(); } }

PresetLibrary::PresetLibrary (juce::File userRoot, juce::File factoryRoot) : userRoot_ (std::move (userRoot)), factoryRoot_ (std::move (factoryRoot))
{
    rescan();
}
const std::vector<PresetEntryModel>& PresetLibrary::entries() const noexcept { return entries_; }
void PresetLibrary::rescan()
{
    entries_.clear();
    for (const auto& root : { factoryRoot_, userRoot_ })
    {
        juce::Array<juce::File> files; if (root.isDirectory()) root.findChildFiles (files, juce::File::findFiles, true, "*" + PresetStorage::fileExtension());
        for (const auto& file : files)
        {
            const auto parsed = PresetStorage::readFile (file); PresetEntryModel entry; entry.file = file;
            if (parsed.status == PresetStorage::ParseStatus::ok) { entry.document = parsed.document; entry.upgradeRequired = false; }
            else { entry.invalid = parsed.status == PresetStorage::ParseStatus::malformed; entry.upgradeRequired = parsed.status == PresetStorage::ParseStatus::unsupportedSchema; entry.document.name = parsed.document.name; entry.document.schemaVersion = parsed.document.schemaVersion; }
            entry.soundFontMissing = ! entry.invalid && resolver_.resolve (entry.document).status == SoundFontResolver::Status::missing;
            entries_.push_back (std::move (entry));
        }
    }
    std::stable_sort (entries_.begin(), entries_.end(), [] (const auto& a, const auto& b) { if (a.document.source != b.document.source) return a.document.source == PresetSource::factory; return a.document.name.compareIgnoreCase (b.document.name) < 0; });
    if (onCatalogueChanged) onCatalogueChanged();
}
std::vector<const PresetEntryModel*> PresetLibrary::search (const PresetQuery& query) const
{
    std::vector<const PresetEntryModel*> result; const auto needle = fold (query.text);
    for (const auto& entry : entries_)
    {
        if (query.category.isNotEmpty() && ! fold (entry.document.category).contains (fold (query.category))) continue;
        if (needle.isNotEmpty()) { juce::String hay = entry.document.name + " " + entry.document.category + " " + entry.document.soundFontName; for (const auto& tag : entry.document.tags) hay += " " + tag; if (! fold (hay).contains (needle)) continue; }
        result.push_back (&entry);
    }
    return result;
}
const PresetEntryModel* PresetLibrary::findByUuid (const juce::String& uuid) const { for (const auto& e : entries_) if (e.document.uuid == uuid) return &e; return nullptr; }
juce::StringArray PresetLibrary::categories() const { juce::StringArray result; for (const auto& e : entries_) if (e.document.category.isNotEmpty() && ! result.contains (e.document.category)) result.add (e.document.category); result.sort (true); return result; }
juce::String PresetLibrary::proposeUniqueName (const juce::String& desired) const
{
    const auto base = PresetStorage::sanitiseFileName (desired);
    // A case-insensitive file system makes "Pad" and "pad" one file, so a name
    // is free only when neither the catalogue nor the disk has it.
    auto exists = [&] (const juce::String& value)
    {
        for (const auto& e : entries_) if (e.document.source == PresetSource::user && e.document.name == value) return true;
        return userRoot_.getChildFile (PresetStorage::sanitiseFileName (value) + PresetStorage::fileExtension()).existsAsFile();
    };
    if (! exists (base)) return base; for (int i = 2; ; ++i) { const auto candidate = base + " (" + juce::String (i) + ")"; if (! exists (candidate)) return candidate; }
}
LibraryStatus PresetLibrary::saveAs (PresetDocument document, const juce::String& displayName, juce::String& uuidOut)
{
    document.source = PresetSource::user; document.name = proposeUniqueName (displayName); document.uuid = juce::Uuid().toString(); document.createdAtMs = document.modifiedAtMs = now();
    const auto file = userRoot_.getChildFile (PresetStorage::sanitiseFileName (document.name) + PresetStorage::fileExtension());
    if (PresetStorage::writeAtomically (document, file) != PresetStorage::WriteStatus::ok) return LibraryStatus::writeFailed;
    uuidOut = document.uuid; rescan(); return LibraryStatus::ok;
}
void PresetLibrary::setSoundFontResolver (SoundFontResolver resolver) { resolver_ = std::move (resolver); rescan(); }
SoundFontResolver::Result PresetLibrary::resolveSoundFont (const PresetDocument& document) const { return resolver_.resolve (document); }
}
