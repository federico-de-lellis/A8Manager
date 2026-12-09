#pragma once

#include <JuceHeader.h>
#include "AppProperties.h"
#include "Assimil8or/Audio/AudioManager.h"
#include "Assimil8or/Editor/EditManager.h"
#include "Assimil8or/Editor/SampleManager/SampleManager.h"
#include "Assimil8or/Preset/PresetProperties.h"
#include "oolib/Properties/PersistentRootProperties.h"
#include "oolib/Properties/RootProperties.h"
#include "oolib/Properties/RuntimeRootProperties.h"

// the application's editing services, set up without a user interface, the way Main.cpp sets them up: an 'edit' preset,
// the AudioManager, the EditManager (which does the editing), and the SampleManager (which provides the sample information
// the EditManager uses). commands use it to edit a preset exactly as the application's editor does
namespace Cli
{
    class EditSession
    {
    public:
        // presetFolder is where samples are read from, and where assigned samples are copied (or converted) to
        explicit EditSession (juce::File presetFolder);
        ~EditSession ();

        // copies presetVT into the edit preset, which loads the information about its samples
        void load (juce::ValueTree presetVT);
        // the edit preset. a copy should be taken before it is changed or written
        juce::ValueTree getPresetVT () { return presetProperties.getValueTree (); }
        EditManager& getEditManager () { return editManager; }
        AudioManager& getAudioManager () { return audioManager; }
        // the SampleProperties for a zone: its sample's status, channels, and length
        juce::ValueTree getSampleProperties (int channelIndex, int zoneIndex) { return sampleManager.getSampleProperties (channelIndex, zoneIndex); }
        // messages the EditManager had for the user (ie. why samples could not be assigned), as "title: message"
        juce::StringArray takeUserMessages ();

    private:
        RootProperties rootProperties;
        PersistentRootProperties persistentRootProperties;
        AppProperties appProperties;
        RuntimeRootProperties runtimeRootProperties;
        PresetProperties presetProperties;
        AudioManager audioManager;
        EditManager editManager;
        SampleManager sampleManager;
        juce::StringArray userMessages;

        JUCE_DECLARE_NON_COPYABLE (EditSession)
    };
}
