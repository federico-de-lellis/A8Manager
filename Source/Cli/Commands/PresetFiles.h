#pragma once

#include <JuceHeader.h>

// reading preset files through the application's parser (Assimil8orPreset)
namespace Cli
{
    struct LoadedPreset
    {
        juce::File file;
        juce::ValueTree presetVT;      // a copy owned by the caller, safe to edit
        juce::ValueTree parseErrorsVT; // ParseErrorList, with a ParseError child per problem
        int fileNumber { 0 };          // from the file name, 0 when the name is not prstNNN.yml

        bool hasParseErrors () const { return parseErrorsVT.getNumChildren () > 0; }
    };

    namespace PresetFiles
    {
        LoadedPreset load (juce::File presetFile);
        // the preset files in folder, ordered by preset number
        juce::Array<juce::File> findPresetFiles (juce::File folder);
        juce::var getParseErrorList (const LoadedPreset& loadedPreset);
        // a channel is written to the preset file when its first zone has a sample, or its settings are not the defaults
        bool isChannelWritten (juce::ValueTree channelVT);
        bool isZoneUsed (juce::ValueTree zoneVT);
        // the zones (as paths, ie. channel.1.zone.2.Sample) of each preset in folder that use sampleName
        std::vector<std::pair<juce::File, juce::StringArray>> findSampleReferences (juce::File folder, const juce::String& sampleName);
    }
}
