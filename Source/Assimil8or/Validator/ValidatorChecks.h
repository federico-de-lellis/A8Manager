#pragma once

#include <JuceHeader.h>
#include "ValidatorResultProperties.h"
#include "../Audio/AudioManager.h"

// the checks the validator makes on a folder and everything in it: names, preset files and the samples they use, audio
// formats, and memory use. they run on the thread that calls processFolder, and report each result through onResult
class ValidatorChecks
{
public:
    // shouldCancel is asked before each entry. onProgress is called with the name of each entry as it is checked
    ValidatorChecks (AudioManager* audioManager, std::function<bool ()> shouldCancel, std::function<void (juce::String entryName)> onProgress,
                     std::function<void (juce::ValueTree validatorResultVT)> onResult);

    // folderVT is a Folder, with its entries, as DirectoryValueTree builds it
    void processFolder (juce::ValueTree folderVT);

private:
    AudioManager* audioManager { nullptr };
    std::function<bool ()> shouldCancel;
    std::function<void (juce::String entryName)> onProgress;
    std::function<void (juce::ValueTree validatorResultVT)> onResult;

    void addResult (juce::String statusType, juce::String statusText);
    void addResult (juce::ValueTree validatorResultsVT);
    bool shouldCancelOperation ();
    std::tuple<uint64_t, std::optional<std::map<juce::String, uint64_t>>> validateFile (juce::File file, juce::ValueTree validatorResultsVT);
    void validateFolder (juce::File folder, juce::ValueTree validatorResultsVT);
};
