#pragma once

#include "CommandResult.h"
#include "ParameterSchema.h"
#include "PresetFiles.h"

// changing and writing presets. everything is written by Assimil8orPreset, the application's own writer. before
// anything is written, the new file text is parsed back, so what is reported (and checked) is what the file will
// actually contain, not just what was asked for
namespace Cli
{
    struct PresetEdit
    {
        juce::String path;
        juce::var value;
        bool resetToDefault { false };
    };

    struct WriteOptions
    {
        bool dryRun { false };
        bool allowParseErrors { false }; // writing a file with parse errors drops the lines that could not be read
        bool allowDataLoss { false };    // write even when values that were not edited would change
        Firmware firmware { Firmware::automatic }; // extended firmware settings can only be edited in presets for it
    };

    namespace PresetEdits
    {
        // the path of the lines a preset keeps from the end of its file (ie. extended firmware settings) that are not compared
        // as parameters: the mix effects, and lines A8Manager does not know
        const juce::String kExtraLinesPath { "extraLines" };

        // every parameter whose value differs between two presets, as paths (ie. channel.3.Pitch), and the extra lines
        // with a tolerance, numbers that differ by less than it (relative to their size) count as the same
        std::vector<FieldChange> diffPresets (juce::ValueTree oldPresetVT, juce::ValueTree newPresetVT, double tolerance = 0.0);
        // a line based diff, '- ' for removed lines, '+ ' for added ones, with one line of context
        juce::String makeTextDiff (const juce::String& oldText, const juce::String& newText);
        // the preset as it is read back from fileText
        juce::ValueTree reparse (const juce::String& fileText);
        // the text Assimil8orPreset writes for presetVT into presetFile (the preset number comes from the file name)
        juce::String render (juce::File presetFile, juce::ValueTree presetVT);

        // applies edits to an existing preset, and writes it unless dryRun or nothing changed
        CommandResult applyEdits (const juce::String& commandName, juce::File presetFile, const std::vector<PresetEdit>& edits, const WriteOptions& writeOptions);

        // writes editedPresetVT, the result of editing originalPresetVT (ie. with the EditManager), to presetFile. nothing is
        // written when the preset did not change. it is refused if the file would not hold exactly editedPresetVT, unless
        // allowDataLoss is set. extraChanges (ie. samples that were copied) are reported before the preset
        CommandResult saveEditedPreset (const juce::String& commandName, juce::File presetFile, juce::ValueTree originalPresetVT, juce::ValueTree editedPresetVT,
                                        const WriteOptions& writeOptions, std::vector<FileChange> extraChanges = {});

        // the error a command returns when a preset it reads has parse errors, and that was not allowed
        CommandResult parseErrorFailure (const juce::String& commandName, const LoadedPreset& loadedPreset);

        // writes presetVT to presetFile as a new preset. an existing presetFile is only replaced when overwrite is
        // set, and is moved to the trash first. it is refused if the preset would not read back the same, unless
        // allowDataLoss is set. on success, fileChange describes what was (or would be) done
        struct WriteResult
        {
            ErrorCode errorCode { ErrorCode::none };
            juce::String errorMessage;
            FileChange fileChange;
        };
        WriteResult writePresetFile (juce::File presetFile, juce::ValueTree presetVT, bool overwrite, const WriteOptions& writeOptions);
    }
}
