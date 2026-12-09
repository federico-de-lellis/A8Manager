#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"

namespace Cli
{
    namespace PresetCommands
    {
        struct ListArgs
        {
            juce::File folder;
        };
        CommandResult list (const ListArgs& args);

        struct ShowArgs
        {
            juce::File presetFile;
            bool includeDefaults { false }; // also report parameters at their default value, and unused channels/zones
            std::optional<int> channel;     // 1-8, when only one channel is wanted
            Firmware firmware { Firmware::automatic }; // with includeDefaults, extended firmware settings at their defaults are only reported for it
        };
        CommandResult show (const ShowArgs& args);

        // the preset as data: the preset parameters, then each channel with its zones. used by show, and by commands that
        // report what a preset contains
        juce::var getPresetData (juce::ValueTree presetVT, bool includeDefaults, std::optional<int> onlyChannel, bool includeExtendedDefaults = false);

        //////////////////////////////////////////////////////////////////////
        // editing (PresetEditCommands.cpp)
        //////////////////////////////////////////////////////////////////////
        struct SetArgs
        {
            juce::File presetFile;
            std::vector<std::pair<juce::String, juce::var>> values; // path and value
            WriteOptions writeOptions;
        };
        CommandResult set (const SetArgs& args);

        struct ResetArgs
        {
            juce::File presetFile;
            juce::StringArray paths;
            WriteOptions writeOptions;
        };
        CommandResult reset (const ResetArgs& args);

        // patch is either an object of path: value pairs, or an array of { "path": ..., "value": ... } and
        // { "path": ..., "default": true } entries, applied in order
        struct ApplyArgs
        {
            juce::File presetFile;
            juce::var patch;
            WriteOptions writeOptions;
        };
        CommandResult apply (const ApplyArgs& args);

        struct RenameArgs
        {
            juce::File presetFile;
            juce::String name;
            WriteOptions writeOptions;
        };
        CommandResult rename (const RenameArgs& args);

        //////////////////////////////////////////////////////////////////////
        // preset files (PresetFileCommands.cpp)
        //////////////////////////////////////////////////////////////////////
        struct CreateArgs
        {
            juce::File folder;
            std::optional<int> number;  // the first free number when not given
            std::optional<juce::String> name;
            juce::File fromPresetFile;  // start from this preset instead of the defaults
            bool overwrite { false };
            WriteOptions writeOptions;
        };
        CommandResult create (const CreateArgs& args);

        struct CopyArgs
        {
            juce::File sourceFile;
            juce::File destination;     // a folder, or a prstNNN.yml file
            std::optional<int> number;  // when destination is a folder
            bool withSamples { false }; // also copy the samples the preset uses, when copying to another folder
            bool overwrite { false };
            WriteOptions writeOptions;
        };
        CommandResult copy (const CopyArgs& args);

        // gives a preset a new number in its folder. the preset number inside the file is updated to match
        struct MoveArgs
        {
            juce::File presetFile;
            int number { 0 };
            bool swap { false };        // when the number is taken, swap the two presets
            WriteOptions writeOptions;
        };
        CommandResult move (const MoveArgs& args);

        struct DeleteArgs
        {
            juce::File presetFile;
            bool dryRun { false };
        };
        // moves the preset file to the trash
        CommandResult deletePreset (const DeleteArgs& args);

        struct DiffArgs
        {
            juce::File firstFile;
            juce::File secondFile;
        };
        CommandResult diff (const DiffArgs& args);

        // writes a preset and the samples it uses into a zip file, as the editor's export does
        struct ExportArgs
        {
            juce::File presetFile;
            juce::File archiveFile;
            bool overwrite { false }; // an existing zip file is moved to the trash first
            WriteOptions writeOptions;
        };
        CommandResult exportArchive (const ExportArgs& args);

        // adds the preset in a zip file (made by export, or the editor) to a folder, with the samples in it. samples are
        // never overwritten: one that is already there must be the same file
        struct ImportArgs
        {
            juce::File archiveFile;
            juce::File folder;
            std::optional<int> number; // the first free number when not given
            bool overwrite { false };  // an existing preset with that number is moved to the trash first
            WriteOptions writeOptions;
        };
        CommandResult importArchive (const ImportArgs& args);

        // the lowest preset number from 1 to 199 with no preset file in folder
        std::optional<int> findFreePresetNumber (juce::File folder);
    }
}
