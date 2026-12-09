# Source lists shared by a8cli and its tests (tests/CMakeLists.txt).
#
# A8CLI_CORE_SOURCES are the application's own sources that the command layer uses. They are compiled
# here as they are, the command line tool never has its own copy of the parsing, writing, or checking code.
# None of them may need a juce_gui_* module.

set(A8CLI_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR})
set(A8CLI_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

set(A8CLI_CORE_SOURCES
    ${A8CLI_ROOT_DIR}/Source/AppProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/SystemServices.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Assimil8orPreset.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/PresetArchive.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Trash.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Extended/ExtendedFirmware.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Extended/ExtendedParameterList.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Extended/ExtendedSettings.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Fixer/FixerEntryProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Fixer/FixerHelpers.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Validator/ValidatorChecks.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Validator/ValidatorResultProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/MidiSetup/MidiSetupFile.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/MidiSetup/MidiSetupProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/PresetManagerProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Audio/AudioManager.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Editor/EditManager.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Editor/SampleManager/SampleManager.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Editor/SampleManager/SampleManagerProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Editor/SampleManager/SampleProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/FileTypeHelpers.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/ChannelProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/ParameterPresetListProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/ParameterPresetsSingleton.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/PresetHelpers.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/PresetProperties.cpp
    ${A8CLI_ROOT_DIR}/Source/Assimil8or/Preset/ZoneProperties.cpp
    # a ValueTree wrapper over the parameter descriptions, with no GUI code in it
    ${A8CLI_ROOT_DIR}/Source/GUI/Assimil8or/Editor/ParameterToolTipData.cpp
    ${A8CLI_ROOT_DIR}/submodules/oolib/oolib/Directory/DirectoryDataProperties.cpp
    ${A8CLI_ROOT_DIR}/submodules/oolib/oolib/Properties/PersistentRootProperties.cpp
    ${A8CLI_ROOT_DIR}/submodules/oolib/oolib/Properties/RootProperties.cpp
    ${A8CLI_ROOT_DIR}/submodules/oolib/oolib/Properties/RuntimeRootProperties.cpp
    ${A8CLI_ROOT_DIR}/submodules/oolib/oolib/ValueTree/ValueTreeHelpers.cpp)

# the command layer: plain functions returning a CommandResult. no printing, argument parsing, or exit ()
set(A8CLI_COMMAND_SOURCES
    ${A8CLI_SOURCE_DIR}/Commands/BuildCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/BuildCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/CommandResult.cpp
    ${A8CLI_SOURCE_DIR}/Commands/CommandResult.h
    ${A8CLI_SOURCE_DIR}/Commands/DirectoryScan.cpp
    ${A8CLI_SOURCE_DIR}/Commands/DirectoryScan.h
    ${A8CLI_SOURCE_DIR}/Commands/EditSession.cpp
    ${A8CLI_SOURCE_DIR}/Commands/EditSession.h
    ${A8CLI_SOURCE_DIR}/Commands/ExtendedParameters.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ExtendedParameters.h
    ${A8CLI_SOURCE_DIR}/Commands/FileOps.cpp
    ${A8CLI_SOURCE_DIR}/Commands/FileOps.h
    ${A8CLI_SOURCE_DIR}/Commands/MidiCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/MidiCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/ParameterSchema.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ParameterSchema.h
    ${A8CLI_SOURCE_DIR}/Commands/ParameterValues.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ParameterValues.h
    ${A8CLI_SOURCE_DIR}/Commands/ParamsCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ParamsCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/PresetCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/PresetEditCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetEdits.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetEdits.h
    ${A8CLI_SOURCE_DIR}/Commands/PresetFileCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetFiles.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetFiles.h
    ${A8CLI_SOURCE_DIR}/Commands/PresetPath.cpp
    ${A8CLI_SOURCE_DIR}/Commands/PresetPath.h
    ${A8CLI_SOURCE_DIR}/Commands/SampleCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/SampleCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/SyncCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/SyncCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/ValidateCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ValidateCommands.h
    ${A8CLI_SOURCE_DIR}/Commands/ZoneCommands.cpp
    ${A8CLI_SOURCE_DIR}/Commands/ZoneCommands.h)

# the command line front end: argument parsing, text and JSON output, exit codes
set(A8CLI_FRONTEND_SOURCES
    ${A8CLI_SOURCE_DIR}/CliApp.cpp
    ${A8CLI_SOURCE_DIR}/CliApp.h
    ${A8CLI_SOURCE_DIR}/CliCommandSpecs.cpp
    ${A8CLI_SOURCE_DIR}/CliText.h
    ${A8CLI_SOURCE_DIR}/CliDebugLog.cpp)

set(A8CLI_INCLUDE_DIRS
    ${A8CLI_ROOT_DIR}/Source
    ${A8CLI_SOURCE_DIR}
    ${OOLIB_INCLUDE_DIR})

set(A8CLI_COMPILE_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    DONT_SET_USING_JUCE_NAMESPACE=1)

# only non-GUI modules. JuceHeader.h includes just the linked modules, so any use of GUI code fails to compile.
# juce_audio_devices is there because SystemServices, which the EditManager uses, can hold the audio device manager
set(A8CLI_LINK_LIBRARIES
    A8ManagerBinaryData
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_data_structures
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
