#include "EditSession.h"
#include "SystemServices.h"
#include "Assimil8or/PresetManagerProperties.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"
#include "oolib/Directory/DirectoryDataProperties.h"

namespace Cli
{
    EditSession::EditSession (juce::File presetFolder)
    {
        persistentRootProperties.wrap (rootProperties.getValueTree (), PersistentRootProperties::WrapperType::owner, PersistentRootProperties::EnableCallbacks::no);
        appProperties.wrap (persistentRootProperties.getValueTree (), AppProperties::WrapperType::owner, AppProperties::EnableCallbacks::no);
        appProperties.setMaxMruEntries (1);
        // the EditManager and SampleManager both work in the most recent folder
        appProperties.setMostRecentFolder (presetFolder.getFullPathName ());
        runtimeRootProperties.wrap (rootProperties.getValueTree (), RuntimeRootProperties::WrapperType::owner, RuntimeRootProperties::EnableCallbacks::no);

        // the edit preset, as Main.cpp's initPresetManager sets it up
        PresetManagerProperties presetManagerProperties (runtimeRootProperties.getValueTree (), PresetManagerProperties::WrapperType::owner, PresetManagerProperties::EnableCallbacks::no);
        presetProperties.wrap ({}, PresetProperties::WrapperType::owner, PresetProperties::EnableCallbacks::no);
        PresetProperties::copyTreeProperties (ParameterPresetsSingleton::getInstance ()->getParameterPresetListProperties ().getParameterPreset (ParameterPresetListProperties::DefaultParameterPresetType),
                                              presetProperties.getValueTree ());
        presetManagerProperties.addPreset ("edit", presetProperties.getValueTree ());
        runtimeRootProperties.getValueTree ().addChild (presetManagerProperties.getValueTree (), -1, nullptr);

        // as Main.cpp's initSystemServices, then the SampleManager part of initAssimil8or
        SystemServices systemServices (runtimeRootProperties.getValueTree (), SystemServices::WrapperType::owner, SystemServices::EnableCallbacks::no);
        audioManager.init (rootProperties.getValueTree ());
        systemServices.setAudioManager (&audioManager);
        editManager.init (rootProperties.getValueTree (), presetManagerProperties.getPreset ("edit"));
        editManager.onUserMessage = [this] (juce::String title, juce::String message)
        {
            userMessages.add (title + ": " + message.replace ("\n\n", " ").replace ("\n", " "));
        };
        systemServices.setEditManager (&editManager);
        // in the application the directory scanner creates this. there is no scanner here, but the SampleManager expects it
        DirectoryDataProperties directoryDataProperties (runtimeRootProperties.getValueTree (), DirectoryDataProperties::WrapperType::owner, DirectoryDataProperties::EnableCallbacks::no);
        sampleManager.init (rootProperties.getValueTree ());
    }

    EditSession::~EditSession ()
    {
        editManager.onUserMessage = nullptr;
    }

    void EditSession::load (juce::ValueTree presetVT)
    {
        PresetProperties::copyTreeProperties (presetVT, presetProperties.getValueTree ());
    }

    juce::StringArray EditSession::takeUserMessages ()
    {
        auto messages { userMessages };
        userMessages.clear ();
        return messages;
    }
}
