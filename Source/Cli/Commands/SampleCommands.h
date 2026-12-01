#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"
#include "Assimil8or/Audio/AudioManager.h"

namespace Cli
{
    namespace SampleCommands
    {
        // format details of an audio file, or of every audio file in a folder, and whether the Assimil8or can play it
        struct InfoArgs
        {
            juce::File target;
        };
        CommandResult info (const InfoArgs& args);

        // assigns samples to a channel's zones, starting at zone, as dropping them on the editor does (EditManager::assignSamples).
        // samples from elsewhere are copied, or converted, into the preset's folder. a stereo sample also sets up the next channel
        // as its right side, and the zones' minimum voltages are spread out
        struct AssignArgs
        {
            juce::File presetFile;
            int channel { 0 }; // 1-8
            int zone { 0 };    // 1-8
            juce::Array<juce::File> files;
            bool replace { false }; // a sample in the preset's folder that has to be converted is replaced by the converted one
            WriteOptions writeOptions;
        };
        CommandResult assign (const AssignArgs& args);

        // converts audio files to a format the Assimil8or plays (integer WAV, 8 to 24 bits, mono or stereo)
        struct ConvertArgs
        {
            juce::Array<juce::File> files;
            juce::File outputFolder; // when not set, the converted file is written next to the original
            bool replace { false };  // the original is moved to the trash, and presets in its folder use the converted file
            WriteOptions writeOptions;
        };
        CommandResult convert (const ConvertArgs& args);

        // writes the two sides of a stereo file as <name>-L.wav and <name>-R.wav, or both mixed as <name>-mono.wav
        struct StereoArgs
        {
            juce::File file;
            bool overwrite { false }; // existing output files are moved to the trash first
            bool dryRun { false };
        };
        CommandResult splitStereo (const StereoArgs& args);
        CommandResult mixToMono (const StereoArgs& args);

        // copies (or converts) samples into a folder. files already there are never overwritten
        struct ImportArgs
        {
            juce::File folder;
            juce::Array<juce::File> files;
            bool dryRun { false };
        };
        CommandResult importSamples (const ImportArgs& args);

        // renames a sample, and changes the presets in its folder that use it to the new name
        struct RenameArgs
        {
            juce::File file;
            juce::String newName; // the original extension is kept when none is given
            WriteOptions writeOptions;
        };
        CommandResult rename (const RenameArgs& args);

        // the file AudioManager::stageSampleForPreset puts sourceFile in, in folder (converted samples become .wav files)
        juce::File getStagedFile (AudioManager& audioManager, juce::File sourceFile, juce::File folder);

        // samples in a folder that no preset in that folder uses. with trash, they are moved to the trash
        struct UnusedArgs
        {
            juce::File folder;
            bool trash { false };
            bool dryRun { false };
        };
        CommandResult unused (const UnusedArgs& args);
    }
}
