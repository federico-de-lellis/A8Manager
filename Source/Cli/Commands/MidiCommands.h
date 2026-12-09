#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"

// the MIDI setups (midi1.yml to midi9.yml) in a folder, read and written by MidiSetupFile. a setup without a file has the
// default values, as in the MIDI configuration window
namespace Cli
{
    namespace MidiCommands
    {
        constexpr auto kNumMidiSetups { 9 };

        struct ShowArgs
        {
            juce::File folder;
            std::optional<int> setup; // 1-9, all when not given
        };
        CommandResult show (const ShowArgs& args);

        // values are by name (mode, assign, basicChannel, ...), as a number or one of the value's labels. basicChannel is
        // the MIDI channel, 1-16
        struct SetArgs
        {
            juce::File folder;
            int setup { 0 };
            std::vector<std::pair<juce::String, juce::String>> values;
            bool dryRun { false };
        };
        CommandResult set (const SetArgs& args);

        // copies one setup's values to others, as the configuration window's clone does
        struct CopyArgs
        {
            juce::File folder;
            int fromSetup { 0 };
            std::vector<int> toSetups;
            bool dryRun { false };
        };
        CommandResult copy (const CopyArgs& args);

        // every MIDI setup value, with its range and labels
        juce::var describeParameters ();
    }
}
