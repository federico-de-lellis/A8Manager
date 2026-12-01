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

        // how octaves are numbered in note names. MIDI note 60 (middle C) is C3 in A8Manager, and C4 in Rossum's manuals
        enum class NoteNaming
        {
            a8manager,
            rossum
        };
        juce::String getNoteNamingName (NoteNaming noteNaming);

        // assigns samples to a channel's zones by the note in their names (ie. 'Piano C3.wav', 'Pad F#2.wav'): highest note in
        // zone 1. each zone's MinVoltage is set halfway (in semitones) between its note and the next lower one, at 1V per
        // octave with zeroVoltNote at 0V, and its PitchOffset so the sample plays at its own pitch for its note's voltage
        struct MultisampleArgs
        {
            juce::File presetFile;
            int channel { 1 };
            juce::Array<juce::File> samples;
            NoteNaming noteNaming { NoteNaming::a8manager };
            std::optional<juce::String> zeroVoltNote; // MIDI note 60 (middle C) when not given
            // also set the channel's ZonesCV to this input (ie. 1A), and its PitchCV to the same input at 0.50, which the
            // manual gives as 1V per octave
            std::optional<juce::String> zonesCv;
            WriteOptions writeOptions;
        };
        CommandResult mapMultisample (const MultisampleArgs& args);

        // the MIDI note number in a name such as 'Piano C3' or 'F#2 pad', or nothing. the last note-like word is used
        std::optional<int> findNoteInName (const juce::String& name, NoteNaming noteNaming = NoteNaming::a8manager);
        std::optional<int> parseNoteName (const juce::String& noteName, NoteNaming noteNaming = NoteNaming::a8manager);
        juce::String getNoteName (int note, NoteNaming noteNaming);

        // the highest the Assimil8or can transpose a sample up (channel Pitch plus zone Pitch Offset), in semitones: 6 octaves
        // at 48 kHz, one octave less each time the sample rate doubles (manual, Pitch)
        double getMaximumUpwardTransposition (double sampleRate);
    }
}
