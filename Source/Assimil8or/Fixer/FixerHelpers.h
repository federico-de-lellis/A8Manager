#pragma once

#include <JuceHeader.h>

namespace FixerHelpers
{
    // a preset that uses a sample, and the zones that use it, as channel and zone indexes (from 0)
    struct SampleReference
    {
        juce::File presetFile;
        juce::ValueTree presetVT; // the preset as read, a copy owned by the caller
        bool hasParseErrors { false };
        std::vector<std::pair<int, int>> zones;
    };

    // the preset files in folder, ordered by preset number
    juce::Array<juce::File> findPresetFiles (juce::File folder);
    // the presets in folder that use the sample sampleName, in preset number order
    std::vector<SampleReference> findSampleReferences (juce::File folder, const juce::String& sampleName);
    // renames sampleFile to newFile, and gives the zones of the presets in its folder that use it the new name. nothing is
    // renamed when one of those presets has lines that could not be read, as saving it would lose them. returns an empty
    // string, or why the sample was not renamed
    juce::String renameSample (juce::File sampleFile, juce::File newFile);
    // the validator's automatic rename: a folder gets a name of at most 31 characters, a file one of at most 47, and a
    // sample's presets are given its new name. returns an empty string, or why it was not renamed
    juce::String autoRename (juce::File fileToRename);
    // renames each of filesToRename automatically, in the order isRenamedBefore gives. returns why any were not renamed
    juce::StringArray autoRename (std::vector<juce::File> filesToRename);
    // the name a file renamed to newName gets: when newName has no extension, it keeps the file's. a folder gets newName
    juce::String getNameKeepingExtension (juce::File file, const juce::String& newName);
    // why name can not be a file's or folder's name on the Assimil8or: it is longer than maxNameLength (which includes the
    // extension), or has characters the module does not accept. empty when it can
    juce::String getNameProblem (const juce::String& name, int maxNameLength);
    // deletes the macOS metadata files among files (._ files, .DS_Store, ...), which the validator offers to remove. they
    // are deleted, not moved to the trash, which on a card would add a .Trashes folder. returns why any were not deleted
    juce::StringArray removeMacMetadata (const std::vector<juce::File>& files);
    // the order renames are made in: files, then folders, the deepest first, so a rename never moves something still to be renamed
    bool isRenamedBefore (const juce::File& first, const juce::File& second);

    // the name the validator's 'rename' fix gives a file whose name is too long, or has characters the Assimil8or does
    // not accept: those characters are removed, then lower case vowels, then the name is shortened, and a number added
    // if another file already has the name. maxNameLength includes the extension. the file is not renamed
    juce::File getAutoRenamedFile (juce::File fileToRename, int maxNameLength);
}
