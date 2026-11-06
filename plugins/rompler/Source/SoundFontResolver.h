#pragma once
#include "PresetModel.h"
namespace aod
{
class SoundFontResolver
{
public:
    enum class Status { resolved, relocated, missing };
    struct Result { Status status = Status::missing; juce::File file; };
    SoundFontResolver();
    explicit SoundFontResolver (juce::Array<juce::File> searchDirectories);
    [[nodiscard]] Result resolve (const PresetDocument&) const;
    [[nodiscard]] Result resolve (const juce::String&, const juce::String&) const;
    [[nodiscard]] static juce::Array<juce::File> defaultSearchDirectories();
private:
    juce::Array<juce::File> searchDirectories_;
};
}
