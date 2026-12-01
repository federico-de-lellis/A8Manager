#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"

// commands that do several of the editor's steps at once, all through the EditManager
namespace Cli
{
    namespace BuildCommands
    {
        // the channel tools' Clone menu: copies a channel's settings, zones, both, or zone minimum voltages to other channels
        enum class CopyWhat
        {
            settings,
            zones,
            settingsAndZones,
            minVoltages
        };
        struct ChannelCopyArgs
        {
            juce::File presetFile;
            int sourceChannel { 0 };          // 1-8
            std::vector<int> destinationChannels; // 1-8
            CopyWhat what { CopyWhat::settings };
            WriteOptions writeOptions;
        };
        CommandResult copyChannel (const ChannelCopyArgs& args);

        // a new preset from a set of samples: one per channel (a drum kit), or one per zone of a channel
        enum class KitLayout
        {
            channels,
            zones
        };
        struct KitArgs
        {
            juce::File folder;                 // where the preset is created, and the samples are copied to
            juce::Array<juce::File> samples;   // in order
            KitLayout layout { KitLayout::channels };
            int firstChannel { 1 };
            std::optional<int> number;         // the first free number when not given
            std::optional<juce::String> name;
            bool oneShot { false };            // set the channels' PlayMode to One Shot
            WriteOptions writeOptions;
        };
        CommandResult buildKit (const KitArgs& args);

        // assigns samples to a channel's zones by the note in their names (ie. 'Piano C3.wav', 'Pad F#2.wav'): highest note in
        // zone 1. each zone's MinVoltage is set halfway (in semitones) between its note and the next lower one, at 1V per
        // octave with zeroVoltNote at 0V, and its PitchOffset so the sample plays at its own pitch for its note's voltage
        struct MultisampleArgs
        {
            juce::File presetFile;
            int channel { 1 };
            juce::Array<juce::File> samples;
            juce::String zeroVoltNote { "C3" };
            std::optional<juce::String> zonesCv; // also set the channel's ZonesCV to this input, ie. 1A
            WriteOptions writeOptions;
        };
        CommandResult mapMultisample (const MultisampleArgs& args);

        // the MIDI note number in a name such as 'Piano C3' or 'F#2 pad' (C3 = 60, as in A8Manager), or nothing
        std::optional<int> findNoteInName (const juce::String& name);
        std::optional<int> parseNoteName (const juce::String& noteName);
    }
}
